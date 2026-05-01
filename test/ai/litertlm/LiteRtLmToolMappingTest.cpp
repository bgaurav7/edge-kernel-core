// Unit tests for tool message mapping — pure data transformation.
// No engine, no pool, no model required.
// RUN UNDER: make test (UBSan, CK_WITH_LITERTLM=ON)

#include <doctest/doctest.h>

#include "LiteRtLmChatMapping.h"

#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>
#include <com/cortexswarm/cortexkernel/core/FinishReason.h>
#include <com/cortexswarm/cortexkernel/core/ToolChoice.h>
#include <com/cortexswarm/cortexkernel/core/ToolChoiceMode.h>
#include <com/cortexswarm/cortexkernel/core/ToolDefinition.h>
#include <com/cortexswarm/cortexkernel/core/ToolParameter.h>
#include <com/cortexswarm/cortexkernel/core/ToolParameterType.h>
#include <com/cortexswarm/cortexkernel/core/ToolResult.h>

#include <nlohmann/json.hpp>

namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_lm = cortexkernel::litertlm;

namespace {

ck_core::ChatMessage makeTextMsg(ck_core::ChatRole role, const std::string& text) {
  ck_core::ChatMessage msg;
  msg.role = role;
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

ck_core::ToolDefinition makeToolDef(const std::string& name,
                                    const std::string& desc,
                                    const std::string& param_name,
                                    ck_core::ToolParameterType param_type) {
  ck_core::ToolParameter p;
  p.name = param_name;
  p.description = param_name + " value";
  p.type = param_type;
  p.required = true;

  ck_core::ToolDefinition td;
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

  TEST_CASE("7.1 TOOL role with nested JSON result preserves full response structure") {
    ck_core::ChatMessage msg;
    msg.role = ck_core::ChatRole::TOOL;

    ck_core::ToolResult tr;
    tr.name = "get_forecast";
    // Complex nested JSON: nested object + array — not covered by existing tests
    tr.result = R"({"data": {"temp": 72, "forecast": ["sunny", "cloudy"]}, "status": "ok"})";
    msg.tool_results = {tr};

    auto json = ck_lm::ToLiteRtLmMessage(msg);

    CHECK(json["role"] == "tool");
    REQUIRE(json["content"].is_array());
    REQUIRE(json["content"].size() == 1);

    const auto& entry = json["content"][0];
    CHECK(entry["name"] == "get_forecast");

    REQUIRE(entry["response"].is_object());
    // Nested object preserved
    CHECK(entry["response"]["data"]["temp"] == 72);
    // Nested array preserved
    REQUIRE(entry["response"]["data"]["forecast"].is_array());
    CHECK(entry["response"]["data"]["forecast"].size() == 2);
    CHECK(entry["response"]["data"]["forecast"][0] == "sunny");
    // Top-level field preserved
    CHECK(entry["response"]["status"] == "ok");
  }

  // ── Test 7.2 ─────────────────────────────────────────────────────────────
  // Deeper than existing one-tool test: verifies suppression holds with TWO
  // tools in the list — count must not affect the NONE suppression logic.

  TEST_CASE("7.2 ToolChoice NONE suppresses two tools — jp.tools empty regardless of count") {
    ck_core::ExecutionSettings settings;
    settings.tool_choice = ck_core::ToolChoice(ck_core::ToolChoiceMode::NONE);
    settings.tools = {
        makeToolDef("get_weather", "Returns weather.", "location",
                    ck_core::ToolParameterType::STRING),
        makeToolDef("get_time", "Returns current time.", "timezone",
                    ck_core::ToolParameterType::STRING),
    };

    std::vector<ck_core::ChatMessage> history = {makeTextMsg(ck_core::ChatRole::USER, "hi")};
    auto preface = ck_lm::BuildLiteRtLmPreface(history, settings, 0);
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

  TEST_CASE("7.3 ToolChoice AUTO with two tools — both schemas preserved by name") {
    ck_core::ExecutionSettings settings;
    settings.tool_choice = ck_core::ToolChoice(ck_core::ToolChoiceMode::AUTO);
    settings.tools = {
        makeToolDef("get_weather", "Returns weather.", "location",
                    ck_core::ToolParameterType::STRING),
        makeToolDef("get_time", "Returns current time.", "timezone",
                    ck_core::ToolParameterType::STRING),
    };

    std::vector<ck_core::ChatMessage> history = {makeTextMsg(ck_core::ChatRole::USER, "hi")};
    auto preface = ck_lm::BuildLiteRtLmPreface(history, settings, 0);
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
    REQUIRE(jp.tools[0]["function"]["parameters"]["properties"].contains("location"));
    CHECK(jp.tools[0]["function"]["parameters"]["properties"]["location"]["type"] == "string");

    // Tool 2 — get_time — has "timezone" property in schema
    CHECK(jp.tools[1]["type"] == "function");
    CHECK(jp.tools[1]["function"]["name"] == "get_time");
    REQUIRE(jp.tools[1]["function"]["parameters"]["properties"].contains("timezone"));
    CHECK(jp.tools[1]["function"]["parameters"]["properties"]["timezone"]["type"] == "string");
  }

  // ── Test 7.4 ─────────────────────────────────────────────────────────────
  // Deeper than existing test: verifies Gemma <|"|> token stripping in the
  // STRING-FORM arguments path (arguments is a JSON string, not an object) —
  // a separate code branch not exercised by the existing object-form test.

  TEST_CASE("7.4 Gemma quote tokens stripped from string-form arguments") {
    // arguments value is a JSON *string* (not an object) containing <|"|> tokens.
    // ExtractToolCalls calls StripSpecialTokens on the string then parses it.
    ::litert::lm::Message response = nlohmann::ordered_json{
        {"role", "model"},
        {"content", ""},
        {"tool_calls",
         nlohmann::ordered_json::array({nlohmann::ordered_json{
             {"type", "function"},
             {"function",
              {{"name", "get_weather"},
               // String-form arguments with <|"|> tokens wrapping the city value
               {"arguments",
                R"({"city": "<|"|>London<|"|>", "units": "<|"|>celsius<|"|>"})"}}}}})}};

    auto result = ck_lm::MessageToInferenceResult(response);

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
