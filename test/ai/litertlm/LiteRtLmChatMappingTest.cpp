#include <doctest/doctest.h>
#include <edgekernel/core/ai/ChatMessage.h>
#include <edgekernel/core/ai/ContentPart.h>
#include <edgekernel/core/ai/ExecutionSettings.h>
#include <edgekernel/core/ai/FinishReason.h>
#include <edgekernel/core/ai/JsonKeys.h>
#include <edgekernel/core/ai/MetadataKeys.h>
#include <edgekernel/core/ai/ToolChoice.h>
#include <edgekernel/core/ai/ToolDefinition.h>
#include <edgekernel/core/ai/ToolResult.h>

#include <nlohmann/json.hpp>

#include "LiteRtLmChatMapping.h"
#include "LiteRtLmWire.h"
#include "runtime/conversation/io_types.h"

namespace litertlm = ::edgekernel::litertlm;

namespace {

namespace ai = ::edgekernel::core::ai;
using JsonKeys = ai::JsonKeys;

ai::ChatMessage makeMsg(ai::ChatRole role, const std::string& text) {
  ai::ChatMessage msg;
  msg.role = role;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

}  // namespace

TEST_SUITE("LiteRtLmChatMapping — offline unit tests") {
  TEST_CASE("single TEXT part → string content") {
    auto msg = makeMsg(ai::ChatRole::USER, "hello");
    auto json = litertlm::ToLiteRtLmMessage(msg);
    CHECK(json[JsonKeys::ROLE] == litertlm::kWireRoleUser);
    CHECK(json[JsonKeys::CONTENT] == "hello");
    CHECK(json[JsonKeys::CONTENT].is_string());
  }

  TEST_CASE("invalid UTF-8 in TEXT is sanitized before JSON serialization") {
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::USER;
    ai::ContentPart part;
    part.type = ai::ContentPartType::TEXT;
    std::string raw = "hi ";
    raw.push_back(static_cast<char>(0xFF));
    raw += "there";
    part.text = raw;
    msg.parts = {part};

    const auto json = litertlm::ToLiteRtLmMessage(msg);
    REQUIRE(json[JsonKeys::CONTENT].is_string());
    const std::string content = json[JsonKeys::CONTENT].get<std::string>();
    CHECK(content.find("\xEF\xBF\xBD") != std::string::npos);
    CHECK(content.find("hi ") == 0);
    CHECK(content.find("there") != std::string::npos);
  }

  TEST_CASE("multiple TEXT parts → concatenated string") {
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::USER;
    ai::ContentPart p1, p2;
    p1.type = ai::ContentPartType::TEXT;
    p1.text = "hello ";
    p2.type = ai::ContentPartType::TEXT;
    p2.text = "world";
    msg.parts = {p1, p2};

    auto json = litertlm::ToLiteRtLmMessage(msg);
    CHECK(json[JsonKeys::CONTENT] == "hello world");
    CHECK(json[JsonKeys::CONTENT].is_string());
  }

  TEST_CASE("ASSISTANT role → model role string") {
    auto msg = makeMsg(ai::ChatRole::ASSISTANT, "hi");
    auto json = litertlm::ToLiteRtLmMessage(msg);
    CHECK(json[JsonKeys::ROLE] == litertlm::kWireRoleModel);
  }

  TEST_CASE("SYSTEM role → system role string") {
    auto msg = makeMsg(ai::ChatRole::SYSTEM, "be helpful");
    auto json = litertlm::ToLiteRtLmMessage(msg);
    CHECK(json[JsonKeys::ROLE] == litertlm::kWireRoleSystem);
  }

  TEST_CASE("USER role → user role string") {
    auto msg = makeMsg(ai::ChatRole::USER, "question");
    auto json = litertlm::ToLiteRtLmMessage(msg);
    CHECK(json[JsonKeys::ROLE] == litertlm::kWireRoleUser);
  }

  TEST_CASE("extractText — string content") {
    auto msg = makeMsg(ai::ChatRole::ASSISTANT, "The Burj Khalifa is tallest.");
    const ::litert::lm::Message response = litertlm::ToLiteRtLmMessage(msg);
    CHECK(response[JsonKeys::CONTENT].get<std::string>() ==
          "The Burj Khalifa is tallest.");
    const auto result =
        litertlm::MessageToInferenceResultFromJson(response.dump());
    CHECK(result.text == "The Burj Khalifa is tallest.");
  }

  TEST_CASE("extractText — array content with text parts") {
    ::litert::lm::Message response = ::litert::lm::Message{
        {JsonKeys::ROLE, litertlm::kWireRoleModel},
        {JsonKeys::CONTENT,
         ::litert::lm::Message::array(
             {::litert::lm::Message{{JsonKeys::TYPE, JsonKeys::TEXT},
                                    {JsonKeys::TEXT, "Hello "}},
              ::litert::lm::Message{{JsonKeys::TYPE, JsonKeys::TEXT},
                                    {JsonKeys::TEXT, "world"}}})}};
    auto result = litertlm::MessageToInferenceResultFromJson(response.dump());
    CHECK(result.text == "Hello world");
  }

  TEST_CASE("toInferenceResult — non-empty text → STOP") {
    ::litert::lm::Message response =
        ::litert::lm::Message{{JsonKeys::ROLE, litertlm::kWireRoleModel},
                              {JsonKeys::CONTENT, "answer"}};
    auto result = litertlm::MessageToInferenceResultFromJson(response.dump());
    CHECK(result.text == "answer");
    CHECK(result.finish_reason == ai::FinishReason::STOP);
  }

  TEST_CASE("toInferenceResult — empty text → OTHER") {
    ::litert::lm::Message response = ::litert::lm::Message{
        {JsonKeys::ROLE, litertlm::kWireRoleModel}, {JsonKeys::CONTENT, ""}};
    auto result = litertlm::MessageToInferenceResultFromJson(response.dump());
    CHECK(result.text.empty());
    CHECK(result.finish_reason == ai::FinishReason::OTHER);
  }

  TEST_CASE("toInferenceResult — tool_calls present → TOOL_CALL") {
    // ParseTextAndToolCalls format:
    // {"type":"function","function":{name,arguments}}
    ::litert::lm::Message response = ::litert::lm::Message{
        {JsonKeys::ROLE, litertlm::kWireRoleModel},
        {JsonKeys::CONTENT, ""},
        {JsonKeys::TOOL_CALLS,
         ::litert::lm::Message::array({::litert::lm::Message{
             {JsonKeys::TYPE, JsonKeys::TYPE_VALUE_FUNCTION},
             {JsonKeys::FUNCTION,
              {{JsonKeys::NAME, "get_weather"},
               {JsonKeys::ARGUMENTS, {{"city", "London"}}}}}}})}};
    auto result = litertlm::MessageToInferenceResultFromJson(response.dump());
    CHECK(result.finish_reason == ai::FinishReason::TOOL_CALL);
    REQUIRE(!result.tool_calls.empty());
    CHECK(result.tool_calls[0].name == "get_weather");
  }

  TEST_CASE(
      "toInferenceResult — tool_calls: synthetic id, argument extraction") {
    ::litert::lm::Message response = ::litert::lm::Message{
        {JsonKeys::ROLE, litertlm::kWireRoleModel},
        {JsonKeys::CONTENT, ""},
        {JsonKeys::TOOL_CALLS,
         ::litert::lm::Message::array({::litert::lm::Message{
             {JsonKeys::TYPE, JsonKeys::TYPE_VALUE_FUNCTION},
             {JsonKeys::FUNCTION,
              {{JsonKeys::NAME, "get_weather"},
               {JsonKeys::ARGUMENTS,
                {{"city", "London"}, {"units", "celsius"}}}}}}})}};
    auto result = litertlm::MessageToInferenceResultFromJson(response.dump());
    REQUIRE(!result.tool_calls.empty());
    const auto& call = result.tool_calls[0];
    CHECK(call.id == "call_get_weather_0");
    CHECK(call.arguments.at("city") == "London");
    CHECK(call.arguments.at("units") == "celsius");
  }

  TEST_CASE(
      "toInferenceResult — Gemma <|\"|> tokens stripped from argument values") {
    // Gemma encodes string values in tool-call JSON using <|"|> as a quote
    // token. ExtractToolCalls must strip these so callers receive plain
    // strings.
    ::litert::lm::Message response = ::litert::lm::Message{
        {JsonKeys::ROLE, litertlm::kWireRoleModel},
        {JsonKeys::CONTENT, ""},
        {JsonKeys::TOOL_CALLS,
         ::litert::lm::Message::array({::litert::lm::Message{
             {JsonKeys::TYPE, JsonKeys::TYPE_VALUE_FUNCTION},
             {JsonKeys::FUNCTION,
              {{JsonKeys::NAME, "get_weather"},
               {JsonKeys::ARGUMENTS,
                {{"location", "<|\"|>Mumbai<|\"|>"},
                 {"unit", "celsius"}}}}}}})}};
    auto result = litertlm::MessageToInferenceResultFromJson(response.dump());
    REQUIRE(!result.tool_calls.empty());
    const auto& call = result.tool_calls[0];
    CHECK(call.arguments.at("location") == "Mumbai");
    CHECK(call.arguments.at("unit") == "celsius");
  }

  TEST_CASE(
      "toInferenceResult — LITERT_WIRE_MESSAGE metadata is sanitized JSON") {
    ::litert::lm::Message response = ::litert::lm::Message{
        {JsonKeys::ROLE, litertlm::kWireRoleModel},
        {JsonKeys::CONTENT, ""},
        {JsonKeys::TOOL_CALLS,
         ::litert::lm::Message::array({::litert::lm::Message{
             {JsonKeys::TYPE, JsonKeys::TYPE_VALUE_FUNCTION},
             {JsonKeys::FUNCTION,
              {{JsonKeys::NAME, "get_weather"},
               {JsonKeys::ARGUMENTS, {{"city", "<|\"|>Delhi<|\"|>"}}}}}}})}};
    auto result = litertlm::MessageToInferenceResultFromJson(response.dump());
    REQUIRE(result.metadata.count(ai::MetadataKeys::LITERT_WIRE_MESSAGE) > 0);
    const auto& wire =
        result.metadata.at(ai::MetadataKeys::LITERT_WIRE_MESSAGE);
    CHECK(wire.find("<|\"|>") == std::string::npos);
    const auto parsed_wire = nlohmann::json::parse(wire);
    CHECK(parsed_wire.is_object());
    CHECK(wire.find("Delhi") != std::string::npos);
  }

  TEST_CASE("ToLiteRtLmMessage — EdgeMMEval pre-pop wire JSON round-trip") {
    const std::string wire =
        R"({"role":"model","content":"","tool_calls":[{"id":"call_get_weather_0","type":"function","function":{"name":"get_weather","arguments":{"city":"Delhi"}}}]})";
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::ASSISTANT;
    msg.metadata[ai::MetadataKeys::LITERT_WIRE_MESSAGE] = wire;
    const auto parsed = litertlm::ToLiteRtLmMessage(msg);
    CHECK(parsed[JsonKeys::ROLE] == litertlm::kWireRoleModel);
    REQUIRE(parsed.contains(JsonKeys::TOOL_CALLS));
    CHECK(parsed[JsonKeys::TOOL_CALLS][0][JsonKeys::FUNCTION][JsonKeys::NAME] ==
          "get_weather");
  }

  TEST_CASE("TOOL role — single JSON result → array with name+response") {
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::TOOL;
    ai::ToolResult tr;
    tr.name = "get_weather";
    tr.result = R"({"temperature": "72", "unit": "F"})";
    msg.tool_results = {tr};

    auto json = litertlm::ToLiteRtLmMessage(msg);
    CHECK(json[JsonKeys::ROLE] == litertlm::kWireRoleTool);
    REQUIRE(json[JsonKeys::CONTENT].is_array());
    REQUIRE(json[JsonKeys::CONTENT].size() == 1);
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::TYPE] ==
          JsonKeys::TYPE_VALUE_TOOL_RESPONSE);
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::NAME] == "get_weather");
    REQUIRE(json[JsonKeys::CONTENT][0][JsonKeys::RESPONSE].is_object());
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::RESPONSE]["temperature"] ==
          "72");
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::RESPONSE]["unit"] == "F");
  }

  TEST_CASE("TOOL role — non-JSON result wrapped as {result:...} object") {
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::TOOL;
    ai::ToolResult tr;
    tr.name = "say_hello";
    tr.result = "Hello, world!";
    msg.tool_results = {tr};

    auto json = litertlm::ToLiteRtLmMessage(msg);
    CHECK(json[JsonKeys::ROLE] == litertlm::kWireRoleTool);
    REQUIRE(json[JsonKeys::CONTENT].is_array());
    REQUIRE(json[JsonKeys::CONTENT].size() == 1);
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::NAME] == "say_hello");
    REQUIRE(json[JsonKeys::CONTENT][0][JsonKeys::RESPONSE].is_object());
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::RESPONSE][JsonKeys::RESULT] ==
          "Hello, world!");
  }

  TEST_CASE("TOOL role — multiple results → array of {name,response} objects") {
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::TOOL;
    ai::ToolResult tr1, tr2;
    tr1.name = "get_weather";
    tr1.result = R"({"temp": "72"})";
    tr2.name = "get_time";
    tr2.result = R"({"time": "12:00"})";
    msg.tool_results = {tr1, tr2};

    auto json = litertlm::ToLiteRtLmMessage(msg);
    CHECK(json[JsonKeys::ROLE] == litertlm::kWireRoleTool);
    REQUIRE(json[JsonKeys::CONTENT].is_array());
    REQUIRE(json[JsonKeys::CONTENT].size() == 2);
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::TYPE] ==
          JsonKeys::TYPE_VALUE_TOOL_RESPONSE);
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::NAME] == "get_weather");
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::RESPONSE]["temp"] == "72");
    CHECK(json[JsonKeys::CONTENT][1][JsonKeys::NAME] == "get_time");
    CHECK(json[JsonKeys::CONTENT][1][JsonKeys::RESPONSE]["time"] == "12:00");
  }

  TEST_CASE("BuildLiteRtLmPreface — injects prior turns verbatim") {
    ai::ExecutionSettings settings;
    std::vector<ai::ChatMessage> history = {
        makeMsg(ai::ChatRole::SYSTEM, "you are helpful"),
        makeMsg(ai::ChatRole::USER, "hello"),
        makeMsg(ai::ChatRole::ASSISTANT, "hi"),
        makeMsg(ai::ChatRole::USER, "final"),
    };
    // last_idx = 3 → inject history[0..2] into preface
    auto preface = litertlm::BuildLiteRtLmPreface(history, settings, 3);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);
    REQUIRE(jp.messages.size() == 3);
    CHECK(jp.messages[0][JsonKeys::ROLE] == litertlm::kWireRoleSystem);
    CHECK(jp.messages[0][JsonKeys::CONTENT] == "you are helpful");
    CHECK(jp.messages[1][JsonKeys::ROLE] == litertlm::kWireRoleUser);
    CHECK(jp.messages[2][JsonKeys::ROLE] == litertlm::kWireRoleModel);
  }

  TEST_CASE(
      "BuildLiteRtLmPreface — zero prefaceCount → empty preface messages") {
    ai::ExecutionSettings settings;
    std::vector<ai::ChatMessage> history = {
        makeMsg(ai::ChatRole::USER, "hello")};
    auto preface = litertlm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);
    CHECK(jp.messages.empty());
  }

  TEST_CASE("TOOL role — isError=true on JSON result sets is_error flag") {
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::TOOL;
    ai::ToolResult tr;
    tr.name = "get_weather";
    tr.result = R"({"temperature": "72", "unit": "F"})";
    tr.is_error = true;
    msg.tool_results = {tr};

    auto json = litertlm::ToLiteRtLmMessage(msg);
    CHECK(json[JsonKeys::ROLE] == litertlm::kWireRoleTool);
    REQUIRE(json[JsonKeys::CONTENT].is_array());
    REQUIRE(json[JsonKeys::CONTENT].size() == 1);
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::TYPE] ==
          JsonKeys::TYPE_VALUE_TOOL_RESPONSE);
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::NAME] == "get_weather");
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::RESPONSE][JsonKeys::IS_ERROR] ==
          true);
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::RESPONSE]["temperature"] ==
          "72");
  }

  TEST_CASE(
      "TOOL role — isError=true on non-JSON result wraps and sets is_error") {
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::TOOL;
    ai::ToolResult tr;
    tr.name = "compute";
    tr.result = "division by zero";
    tr.is_error = true;
    msg.tool_results = {tr};

    auto json = litertlm::ToLiteRtLmMessage(msg);
    CHECK(json[JsonKeys::ROLE] == litertlm::kWireRoleTool);
    REQUIRE(json[JsonKeys::CONTENT].is_array());
    REQUIRE(json[JsonKeys::CONTENT].size() == 1);
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::NAME] == "compute");
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::RESPONSE][JsonKeys::IS_ERROR] ==
          true);
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::RESPONSE][JsonKeys::RESULT] ==
          "division by zero");
  }

  TEST_CASE(
      "BuildLiteRtLmPreface — ToolChoice NONE omits tools and tool_choice "
      "key") {
    ai::ExecutionSettings settings;
    settings.tool_choice = ai::ToolChoice(ai::ToolChoiceMode::NONE);
    ai::ToolDefinition td;
    td.name = "get_weather";
    td.description = "Returns weather";
    settings.tools = {td};
    std::vector<ai::ChatMessage> history = {makeMsg(ai::ChatRole::USER, "hi")};
    auto preface = litertlm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);
    // Tools suppressed: empty array so Jinja template sees a valid sequence.
    REQUIRE(jp.tools.is_array());
    CHECK(jp.tools.empty());
    // No tool_choice key injected into extra_context.
    CHECK_FALSE(jp.extra_context.contains("tool_choice"));
  }

  TEST_CASE(
      "BuildLiteRtLmPreface — ToolChoice REQUIRED sets "
      "extra_context.tool_choice=required") {
    ai::ExecutionSettings settings;
    settings.tool_choice = ai::ToolChoice(ai::ToolChoiceMode::REQUIRED);
    std::vector<ai::ChatMessage> history = {makeMsg(ai::ChatRole::USER, "hi")};
    auto preface = litertlm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);
    REQUIRE(jp.extra_context.is_object());
    CHECK(jp.extra_context["tool_choice"] == "required");
    CHECK(!jp.extra_context.contains("tool_choice_function"));
  }

  TEST_CASE(
      "BuildLiteRtLmPreface — ToolChoice REQUIRED with forced name sets "
      "tool_choice_function") {
    ai::ExecutionSettings settings;
    settings.tool_choice =
        ai::ToolChoice(ai::ToolChoiceMode::REQUIRED,
                       std::optional<std::string>("get_weather"));
    std::vector<ai::ChatMessage> history = {makeMsg(ai::ChatRole::USER, "hi")};
    auto preface = litertlm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);
    REQUIRE(jp.extra_context.is_object());
    CHECK(jp.extra_context["tool_choice"] == "required");
    CHECK(jp.extra_context["tool_choice_function"] == "get_weather");
  }

  TEST_CASE(
      "BuildLiteRtLmPreface — ToolChoice AUTO sets "
      "extra_context.tool_choice=auto") {
    ai::ExecutionSettings settings;
    settings.tool_choice = ai::ToolChoice(ai::ToolChoiceMode::AUTO);
    std::vector<ai::ChatMessage> history = {makeMsg(ai::ChatRole::USER, "hi")};
    auto preface = litertlm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);
    REQUIRE(jp.extra_context.is_object());
    CHECK(jp.extra_context["tool_choice"] == "auto");
  }

  TEST_CASE("BuildLiteRtLmPreface — no ToolChoice → empty extra_context") {
    ai::ExecutionSettings settings;
    std::vector<ai::ChatMessage> history = {makeMsg(ai::ChatRole::USER, "hi")};
    auto preface = litertlm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);
    REQUIRE(jp.extra_context.is_object());
    CHECK(!jp.extra_context.contains("tool_choice"));
  }

  TEST_CASE(
      "BuildLiteRtLmPreface — tools emitted as {type:function,function:{...}} "
      "for Gemma4") {
    ai::ToolParameter locParam;
    locParam.name = "location";
    locParam.description = "City name";
    locParam.type = ai::ToolParameterType::STRING;
    locParam.required = true;

    ai::ToolDefinition weatherTool;
    weatherTool.name = "get_weather";
    weatherTool.description = "Gets weather.";
    weatherTool.parameters = {locParam};

    ai::ExecutionSettings settings;
    settings.tools = {weatherTool};

    std::vector<ai::ChatMessage> history = {makeMsg(ai::ChatRole::USER, "hi")};
    auto preface = litertlm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);

    REQUIRE(jp.tools.is_array());
    REQUIRE(jp.tools.size() == 1);
    const auto& tool = jp.tools[0];
    CHECK(tool[JsonKeys::TYPE] == JsonKeys::TYPE_VALUE_FUNCTION);
    REQUIRE(tool[JsonKeys::FUNCTION].is_object());
    CHECK(tool[JsonKeys::FUNCTION][JsonKeys::NAME] == "get_weather");
    CHECK(tool[JsonKeys::FUNCTION]["description"] == "Gets weather.");
    CHECK(tool[JsonKeys::FUNCTION][JsonKeys::PARAMETERS][JsonKeys::PROPERTIES]
              ["location"][JsonKeys::TYPE] == "string");
  }
}
