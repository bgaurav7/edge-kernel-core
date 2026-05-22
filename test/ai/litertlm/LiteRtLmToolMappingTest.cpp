// Unit tests for tool message mapping — pure data transformation.
// No engine, no pool, no model required.
// RUN UNDER: make test (UBSan, CK_WITH_LITERTLM=ON)

#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ContentPart.h>
#include <cortexkernel/core/ai/ExecutionSettings.h>
#include <cortexkernel/core/ai/FinishReason.h>
#include <cortexkernel/core/ai/JsonKeys.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/ToolChoice.h>
#include <cortexkernel/core/ai/ToolDefinition.h>
#include <cortexkernel/core/ai/ToolParameterType.h>
#include <cortexkernel/core/ai/ToolResult.h>
#include <doctest/doctest.h>

#include <nlohmann/json.hpp>

#include "LiteRtLmChatMapping.h"
#include "LiteRtLmWire.h"

namespace litertlm = ::cortexkernel::litertlm;

namespace {

namespace ai = ::cortexkernel::core::ai;
using JsonKeys = ai::JsonKeys;

ai::ChatMessage makeTextMsg(ai::ChatRole role, const std::string& text) {
  ai::ChatMessage msg;
  msg.role = role;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

ai::ToolDefinition makeToolDef(const std::string& name, const std::string& desc,
                               const std::string& param_name,
                               ai::ToolParameterType param_type) {
  ai::ToolParameter p;
  p.name = param_name;
  p.description = param_name + " value";
  p.type = param_type;
  p.required = true;

  ai::ToolDefinition td;
  td.name = name;
  td.description = desc;
  td.parameters = {p};
  return td;
}

}  // namespace

TEST_SUITE("LiteRtLmToolMapping — offline unit tests") {
  // ── Test 7.1 ─────────────────────────────────────────────────────────────
  // Deeper than existing single-field test: verifies nested JSON response
  // structure (nested object + array) survives the mapping round-trip.

  TEST_CASE(
      "7.1 TOOL role with nested JSON result preserves full response "
      "structure") {
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::TOOL;

    ai::ToolResult tr;
    tr.name = "get_forecast";
    // Complex nested JSON: nested object + array — not covered by existing
    // tests
    tr.result =
        R"({"data": {"temp": 72, "forecast": ["sunny", "cloudy"]}, "status": "ok"})";
    msg.tool_results = {tr};

    auto json = litertlm::ToLiteRtLmMessage(msg);

    CHECK(json[JsonKeys::ROLE] == litertlm::kWireRoleTool);
    REQUIRE(json[JsonKeys::CONTENT].is_array());
    REQUIRE(json[JsonKeys::CONTENT].size() == 1);

    const auto& entry = json[JsonKeys::CONTENT][0];
    CHECK(entry[JsonKeys::NAME] == "get_forecast");

    REQUIRE(entry[JsonKeys::RESPONSE].is_object());
    // Nested object preserved
    CHECK(entry[JsonKeys::RESPONSE]["data"]["temp"] == 72);
    // Nested array preserved
    REQUIRE(entry[JsonKeys::RESPONSE]["data"]["forecast"].is_array());
    CHECK(entry[JsonKeys::RESPONSE]["data"]["forecast"].size() == 2);
    CHECK(entry[JsonKeys::RESPONSE]["data"]["forecast"][0] == "sunny");
    // Top-level field preserved
    CHECK(entry[JsonKeys::RESPONSE]["status"] == "ok");
  }

  // ── Test 7.2 ─────────────────────────────────────────────────────────────
  // Deeper than existing one-tool test: verifies suppression holds with TWO
  // tools in the list — count must not affect the NONE suppression logic.

  TEST_CASE(
      "7.2 ToolChoice NONE suppresses two tools — jp.tools empty regardless of "
      "count") {
    ai::ExecutionSettings settings;
    settings.tool_choice = ai::ToolChoice(ai::ToolChoiceMode::NONE);
    settings.tools = {
        makeToolDef("get_weather", "Returns weather.", "location",
                    ai::ToolParameterType::STRING),
        makeToolDef("get_time", "Returns current time.", "timezone",
                    ai::ToolParameterType::STRING),
    };

    std::vector<ai::ChatMessage> history = {
        makeTextMsg(ai::ChatRole::USER, "hi")};
    auto preface = litertlm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);

    // Both tools must be suppressed (NONE → empty tools array)
    REQUIRE(jp.tools.is_array());
    CHECK(jp.tools.empty());
    // No tool_choice key in extra_context for NONE
    CHECK_FALSE(jp.extra_context.contains("tool_choice"));
  }

  // ── Test 7.3 ─────────────────────────────────────────────────────────────
  // Genuinely new: two tools with AUTO — verifies BOTH schemas are present,
  // each with the correct property, after the mapping round-trip.

  TEST_CASE(
      "7.3 ToolChoice AUTO with two tools — both schemas preserved by name") {
    ai::ExecutionSettings settings;
    settings.tool_choice = ai::ToolChoice(ai::ToolChoiceMode::AUTO);
    settings.tools = {
        makeToolDef("get_weather", "Returns weather.", "location",
                    ai::ToolParameterType::STRING),
        makeToolDef("get_time", "Returns current time.", "timezone",
                    ai::ToolParameterType::STRING),
    };

    std::vector<ai::ChatMessage> history = {
        makeTextMsg(ai::ChatRole::USER, "hi")};
    auto preface = litertlm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);

    // AUTO mode sets tool_choice key
    REQUIRE(jp.extra_context.is_object());
    CHECK(jp.extra_context["tool_choice"] == "auto");

    // Both tools present
    REQUIRE(jp.tools.is_array());
    REQUIRE(jp.tools.size() == 2);

    // Tool 1 — get_weather — has "location" property in schema
    CHECK(jp.tools[0]["type"] == "function");
    CHECK(jp.tools[0]["function"]["name"] == "get_weather");
    REQUIRE(jp.tools[0]["function"]["parameters"]["properties"].contains(
        "location"));
    CHECK(jp.tools[0]["function"]["parameters"]["properties"]["location"]
                  ["type"] == "string");

    // Tool 2 — get_time — has "timezone" property in schema
    CHECK(jp.tools[1]["type"] == "function");
    CHECK(jp.tools[1]["function"]["name"] == "get_time");
    REQUIRE(jp.tools[1]["function"]["parameters"]["properties"].contains(
        "timezone"));
    CHECK(jp.tools[1]["function"]["parameters"]["properties"]["timezone"]
                  ["type"] == "string");
  }

  // ── Test 7.5 ─────────────────────────────────────────────────────────────
  // Non-string ToolParameterType values map to JSON Schema types (not all
  // coerced to "string").

  TEST_CASE("7.5 BuildLiteRtLmPreface — non-string parameter types in schema") {
    ai::ToolParameter countParam;
    countParam.name = "count";
    countParam.description = "Item count";
    countParam.type = ai::ToolParameterType::INTEGER;
    countParam.required = true;

    ai::ToolParameter ratioParam;
    ratioParam.name = "ratio";
    ratioParam.description = "Weight ratio";
    ratioParam.type = ai::ToolParameterType::FLOAT;
    ratioParam.required = false;

    ai::ToolParameter flagParam;
    flagParam.name = "dry_run";
    flagParam.description = "Skip side effects";
    flagParam.type = ai::ToolParameterType::BOOLEAN;
    flagParam.required = false;

    ai::ToolParameter metaParam;
    metaParam.name = "meta";
    metaParam.description = "Extra fields";
    metaParam.type = ai::ToolParameterType::OBJECT;
    metaParam.required = false;

    ai::ToolParameter tagsParam;
    tagsParam.name = "tags";
    tagsParam.description = "Labels";
    tagsParam.type = ai::ToolParameterType::ARRAY;
    tagsParam.enum_values = {"a", "b"};
    tagsParam.required = false;

    ai::ToolDefinition tool;
    tool.name = "configure";
    tool.description = "Configure runtime.";
    tool.parameters = {countParam, ratioParam, flagParam, metaParam, tagsParam};

    ai::ExecutionSettings settings;
    settings.tools = {tool};

    std::vector<ai::ChatMessage> history = {
        makeTextMsg(ai::ChatRole::USER, "hi")};
    auto preface = litertlm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);

    REQUIRE(jp.tools.size() == 1);
    const auto& props = jp.tools[0]["function"]["parameters"]["properties"];
    CHECK(props["count"]["type"] == "integer");
    CHECK(props["ratio"]["type"] == "number");
    CHECK(props["dry_run"]["type"] == "boolean");
    CHECK(props["meta"]["type"] == "object");
    CHECK(props["tags"]["type"] == "array");
    REQUIRE(props["tags"]["enum"].is_array());
    CHECK(props["tags"]["enum"].size() == 2);
    CHECK(props["tags"]["enum"][0] == "a");

    const auto& required = jp.tools[0]["function"]["parameters"]["required"];
    REQUIRE(required.is_array());
    REQUIRE(required.size() == 1);
    CHECK(required[0] == "count");
  }

  // ── Test 7.4 ─────────────────────────────────────────────────────────────
  // Deeper than existing test: verifies Gemma <|"|> token stripping in the
  // STRING-FORM arguments path (arguments is a JSON string, not an object) —
  // a separate code branch not exercised by the existing object-form test.

  TEST_CASE("7.4 Gemma quote tokens stripped from string-form arguments") {
    // arguments value is a JSON *string* (not an object) containing <|"|>
    // tokens. ExtractToolCalls calls StripSpecialTokens on the string then
    // parses it.
    ::litert::lm::Message response = nlohmann::ordered_json{
        {JsonKeys::ROLE, litertlm::kWireRoleModel},
        {JsonKeys::CONTENT, ""},
        {JsonKeys::TOOL_CALLS,
         nlohmann::ordered_json::array({nlohmann::ordered_json{
             {JsonKeys::TYPE, JsonKeys::TYPE_VALUE_FUNCTION},
             {JsonKeys::FUNCTION,
              {{JsonKeys::NAME, "get_weather"},
               // String-form arguments with <|"|> tokens wrapping the city
               // value
               {JsonKeys::ARGUMENTS,
                R"({"city": "<|"|>London<|"|>", "units": "<|"|>celsius<|"|>"})"}}}}})}};

    auto result = litertlm::MessageToInferenceResult(response);

    REQUIRE(!result.tool_calls.empty());
    const auto& call = result.tool_calls[0];
    CHECK(call.name == "get_weather");
    // Tokens stripped, values are plain strings
    CHECK(call.arguments.at("city") == "London");
    CHECK(call.arguments.at("units") == "celsius");
    // No Gemma tokens remain in the argument values
    CHECK(call.arguments.at("city").find("<|") == std::string::npos);
    CHECK(call.arguments.at("units").find("<|") == std::string::npos);
  }

}  // TEST_SUITE
