#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmChatMapping.h"

#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>
#include <com/cortexswarm/cortexkernel/core/FinishReason.h>
#include <com/cortexswarm/cortexkernel/core/ToolDefinition.h>
#include <com/cortexswarm/cortexkernel/core/ToolParameter.h>
#include <com/cortexswarm/cortexkernel/core/ToolParameterType.h>
#include <com/cortexswarm/cortexkernel/core/ToolChoice.h>
#include <com/cortexswarm/cortexkernel/core/ToolChoiceMode.h>
#include <com/cortexswarm/cortexkernel/core/ToolResult.h>

#include <nlohmann/json.hpp>

namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_lm = cortexkernel::litertlm;

namespace {

ck_core::ChatMessage makeMsg(ck_core::ChatRole role, const std::string& text) {
  ck_core::ChatMessage msg;
  msg.role = role;
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

}  // namespace

TEST_SUITE("LiteRtLmChatMapping — offline unit tests") {

  TEST_CASE("single TEXT part → string content") {
    auto msg = makeMsg(ck_core::ChatRole::USER, "hello");
    auto json = ck_lm::ToLiteRtLmMessage(msg);
    CHECK(json["role"] == "user");
    CHECK(json["content"] == "hello");
    CHECK(json["content"].is_string());
  }

  TEST_CASE("multiple TEXT parts → concatenated string") {
    ck_core::ChatMessage msg;
    msg.role = ck_core::ChatRole::USER;
    ck_core::ContentPart p1, p2;
    p1.type = ck_core::ContentPartType::TEXT;
    p1.text = "hello ";
    p2.type = ck_core::ContentPartType::TEXT;
    p2.text = "world";
    msg.parts = {p1, p2};

    auto json = ck_lm::ToLiteRtLmMessage(msg);
    CHECK(json["content"] == "hello world");
    CHECK(json["content"].is_string());
  }

  TEST_CASE("ASSISTANT role → model role string") {
    auto msg = makeMsg(ck_core::ChatRole::ASSISTANT, "hi");
    auto json = ck_lm::ToLiteRtLmMessage(msg);
    CHECK(json["role"] == "model");
  }

  TEST_CASE("SYSTEM role → system role string") {
    auto msg = makeMsg(ck_core::ChatRole::SYSTEM, "be helpful");
    auto json = ck_lm::ToLiteRtLmMessage(msg);
    CHECK(json["role"] == "system");
  }

  TEST_CASE("USER role → user role string") {
    auto msg = makeMsg(ck_core::ChatRole::USER, "question");
    auto json = ck_lm::ToLiteRtLmMessage(msg);
    CHECK(json["role"] == "user");
  }

  TEST_CASE("extractText — string content") {
    ::litert::lm::Message response =
        nlohmann::ordered_json{{"role", "model"}, {"content", "The Burj Khalifa is tallest."}};
    auto result = ck_lm::MessageToInferenceResult(response);
    CHECK(result.text == "The Burj Khalifa is tallest.");
  }

  TEST_CASE("extractText — array content with text parts") {
    ::litert::lm::Message response =
        nlohmann::ordered_json{{"role", "model"},
                               {"content", nlohmann::ordered_json::array(
                                               {nlohmann::ordered_json{{"type", "text"},
                                                                       {"text", "Hello "}},
                                                nlohmann::ordered_json{{"type", "text"},
                                                                       {"text", "world"}}})}};
    auto result = ck_lm::MessageToInferenceResult(response);
    CHECK(result.text == "Hello world");
  }

  TEST_CASE("toInferenceResult — non-empty text → STOP") {
    ::litert::lm::Message response =
        nlohmann::ordered_json{{"role", "model"}, {"content", "answer"}};
    auto result = ck_lm::MessageToInferenceResult(response);
    CHECK(result.text == "answer");
    CHECK(result.finish_reason == ck_core::FinishReason::STOP);
  }

  TEST_CASE("toInferenceResult — empty text → OTHER") {
    ::litert::lm::Message response =
        nlohmann::ordered_json{{"role", "model"}, {"content", ""}};
    auto result = ck_lm::MessageToInferenceResult(response);
    CHECK(result.text.empty());
    CHECK(result.finish_reason == ck_core::FinishReason::OTHER);
  }

  TEST_CASE("toInferenceResult — tool_calls present → TOOL_CALL") {
    // ParseTextAndToolCalls format: {"type":"function","function":{name,arguments}}
    ::litert::lm::Message response = nlohmann::ordered_json{
        {"role", "model"},
        {"content", ""},
        {"tool_calls",
         nlohmann::ordered_json::array({nlohmann::ordered_json{
             {"type", "function"},
             {"function",
              {{"name", "get_weather"}, {"arguments", {{"city", "London"}}}}}}})}};
    auto result = ck_lm::MessageToInferenceResult(response);
    CHECK(result.finish_reason == ck_core::FinishReason::TOOL_CALL);
    REQUIRE(!result.tool_calls.empty());
    CHECK(result.tool_calls[0].name == "get_weather");
  }

  TEST_CASE("toInferenceResult — tool_calls: synthetic id, argument extraction") {
    ::litert::lm::Message response = nlohmann::ordered_json{
        {"role", "model"},
        {"content", ""},
        {"tool_calls",
         nlohmann::ordered_json::array({nlohmann::ordered_json{
             {"type", "function"},
             {"function",
              {{"name", "get_weather"},
               {"arguments", {{"city", "London"}, {"units", "celsius"}}}}}}})}};
    auto result = ck_lm::MessageToInferenceResult(response);
    REQUIRE(!result.tool_calls.empty());
    const auto& call = result.tool_calls[0];
    CHECK(call.id == "call_get_weather_0");
    CHECK(call.arguments.at("city") == "London");
    CHECK(call.arguments.at("units") == "celsius");
  }

  TEST_CASE("toInferenceResult — Gemma <|\"|> tokens stripped from argument values") {
    // Gemma encodes string values in tool-call JSON using <|"|> as a quote token.
    // ExtractToolCalls must strip these so callers receive plain strings.
    ::litert::lm::Message response = nlohmann::ordered_json{
        {"role", "model"},
        {"content", ""},
        {"tool_calls",
         nlohmann::ordered_json::array({nlohmann::ordered_json{
             {"type", "function"},
             {"function",
              {{"name", "get_weather"},
               {"arguments", {{"location", "<|\"|>Mumbai<|\"|>"}, {"unit", "celsius"}}}}}}})}};
    auto result = ck_lm::MessageToInferenceResult(response);
    REQUIRE(!result.tool_calls.empty());
    const auto& call = result.tool_calls[0];
    CHECK(call.arguments.at("location") == "Mumbai");
    CHECK(call.arguments.at("unit") == "celsius");
  }

  TEST_CASE("TOOL role — single JSON result → array with name+response") {
    ck_core::ChatMessage msg;
    msg.role = ck_core::ChatRole::TOOL;
    ck_core::ToolResult tr;
    tr.name = "get_weather";
    tr.result = R"({"temperature": "72", "unit": "F"})";
    msg.tool_results = {tr};

    auto json = ck_lm::ToLiteRtLmMessage(msg);
    CHECK(json["role"] == "tool");
    REQUIRE(json["content"].is_array());
    REQUIRE(json["content"].size() == 1);
    CHECK(json["content"][0]["name"] == "get_weather");
    REQUIRE(json["content"][0]["response"].is_object());
    CHECK(json["content"][0]["response"]["temperature"] == "72");
    CHECK(json["content"][0]["response"]["unit"] == "F");
  }

  TEST_CASE("TOOL role — non-JSON result wrapped as {result:...} object") {
    ck_core::ChatMessage msg;
    msg.role = ck_core::ChatRole::TOOL;
    ck_core::ToolResult tr;
    tr.name = "say_hello";
    tr.result = "Hello, world!";
    msg.tool_results = {tr};

    auto json = ck_lm::ToLiteRtLmMessage(msg);
    CHECK(json["role"] == "tool");
    REQUIRE(json["content"].is_array());
    REQUIRE(json["content"].size() == 1);
    CHECK(json["content"][0]["name"] == "say_hello");
    REQUIRE(json["content"][0]["response"].is_object());
    CHECK(json["content"][0]["response"]["result"] == "Hello, world!");
  }

  TEST_CASE("TOOL role — multiple results → array of {name,response} objects") {
    ck_core::ChatMessage msg;
    msg.role = ck_core::ChatRole::TOOL;
    ck_core::ToolResult tr1, tr2;
    tr1.name = "get_weather";
    tr1.result = R"({"temp": "72"})";
    tr2.name = "get_time";
    tr2.result = R"({"time": "12:00"})";
    msg.tool_results = {tr1, tr2};

    auto json = ck_lm::ToLiteRtLmMessage(msg);
    CHECK(json["role"] == "tool");
    REQUIRE(json["content"].is_array());
    REQUIRE(json["content"].size() == 2);
    CHECK(json["content"][0]["name"] == "get_weather");
    CHECK(json["content"][0]["response"]["temp"] == "72");
    CHECK(json["content"][1]["name"] == "get_time");
    CHECK(json["content"][1]["response"]["time"] == "12:00");
  }

  TEST_CASE("BuildLiteRtLmPreface — injects prior turns verbatim") {
    ck_core::ExecutionSettings settings;
    std::vector<ck_core::ChatMessage> history = {
        makeMsg(ck_core::ChatRole::SYSTEM, "you are helpful"),
        makeMsg(ck_core::ChatRole::USER, "hello"),
        makeMsg(ck_core::ChatRole::ASSISTANT, "hi"),
        makeMsg(ck_core::ChatRole::USER, "final"),
    };
    // last_idx = 3 → inject history[0..2] into preface
    auto preface = ck_lm::BuildLiteRtLmPreface(history, settings, 3);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);
    REQUIRE(jp.messages.size() == 3);
    CHECK(jp.messages[0]["role"] == "system");
    CHECK(jp.messages[0]["content"] == "you are helpful");
    CHECK(jp.messages[1]["role"] == "user");
    CHECK(jp.messages[2]["role"] == "model");
  }

  TEST_CASE("BuildLiteRtLmPreface — zero prefaceCount → empty preface messages") {
    ck_core::ExecutionSettings settings;
    std::vector<ck_core::ChatMessage> history = {makeMsg(ck_core::ChatRole::USER, "hello")};
    auto preface = ck_lm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);
    CHECK(jp.messages.empty());
  }

  TEST_CASE("TOOL role — isError=true on JSON result sets is_error flag") {
    ck_core::ChatMessage msg;
    msg.role = ck_core::ChatRole::TOOL;
    ck_core::ToolResult tr;
    tr.name = "get_weather";
    tr.result = R"({"temperature": "72", "unit": "F"})";
    tr.is_error = true;
    msg.tool_results = {tr};

    auto json = ck_lm::ToLiteRtLmMessage(msg);
    CHECK(json["role"] == "tool");
    REQUIRE(json["content"].is_array());
    REQUIRE(json["content"].size() == 1);
    CHECK(json["content"][0]["name"] == "get_weather");
    CHECK(json["content"][0]["response"]["is_error"] == true);
    CHECK(json["content"][0]["response"]["temperature"] == "72");
  }

  TEST_CASE("TOOL role — isError=true on non-JSON result wraps and sets is_error") {
    ck_core::ChatMessage msg;
    msg.role = ck_core::ChatRole::TOOL;
    ck_core::ToolResult tr;
    tr.name = "compute";
    tr.result = "division by zero";
    tr.is_error = true;
    msg.tool_results = {tr};

    auto json = ck_lm::ToLiteRtLmMessage(msg);
    CHECK(json["role"] == "tool");
    REQUIRE(json["content"].is_array());
    REQUIRE(json["content"].size() == 1);
    CHECK(json["content"][0]["name"] == "compute");
    CHECK(json["content"][0]["response"]["is_error"] == true);
    CHECK(json["content"][0]["response"]["result"] == "division by zero");
  }

  TEST_CASE("BuildLiteRtLmPreface — ToolChoice NONE omits tools and tool_choice key") {
    ck_core::ExecutionSettings settings;
    settings.tool_choice = ck_core::ToolChoice(ck_core::ToolChoiceMode::NONE);
    ck_core::ToolDefinition td;
    td.name = "get_weather";
    td.description = "Returns weather";
    settings.tools = {td};
    std::vector<ck_core::ChatMessage> history = {makeMsg(ck_core::ChatRole::USER, "hi")};
    auto preface = ck_lm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);
    // Tools suppressed: empty array so Jinja template sees a valid sequence.
    REQUIRE(jp.tools.is_array());
    CHECK(jp.tools.empty());
    // No tool_choice key injected into extra_context.
    CHECK_FALSE(jp.extra_context.contains("tool_choice"));
  }

  TEST_CASE("BuildLiteRtLmPreface — ToolChoice REQUIRED sets extra_context.tool_choice=required") {
    ck_core::ExecutionSettings settings;
    settings.tool_choice = ck_core::ToolChoice(ck_core::ToolChoiceMode::REQUIRED);
    std::vector<ck_core::ChatMessage> history = {makeMsg(ck_core::ChatRole::USER, "hi")};
    auto preface = ck_lm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);
    REQUIRE(jp.extra_context.is_object());
    CHECK(jp.extra_context["tool_choice"] == "required");
    CHECK(!jp.extra_context.contains("tool_choice_function"));
  }

  TEST_CASE("BuildLiteRtLmPreface — ToolChoice REQUIRED with forced name sets tool_choice_function") {
    ck_core::ExecutionSettings settings;
    settings.tool_choice = ck_core::ToolChoice(ck_core::ToolChoiceMode::REQUIRED,
                                               std::optional<std::string>("get_weather"));
    std::vector<ck_core::ChatMessage> history = {makeMsg(ck_core::ChatRole::USER, "hi")};
    auto preface = ck_lm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);
    REQUIRE(jp.extra_context.is_object());
    CHECK(jp.extra_context["tool_choice"] == "required");
    CHECK(jp.extra_context["tool_choice_function"] == "get_weather");
  }

  TEST_CASE("BuildLiteRtLmPreface — ToolChoice AUTO sets extra_context.tool_choice=auto") {
    ck_core::ExecutionSettings settings;
    settings.tool_choice = ck_core::ToolChoice(ck_core::ToolChoiceMode::AUTO);
    std::vector<ck_core::ChatMessage> history = {makeMsg(ck_core::ChatRole::USER, "hi")};
    auto preface = ck_lm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);
    REQUIRE(jp.extra_context.is_object());
    CHECK(jp.extra_context["tool_choice"] == "auto");
  }

  TEST_CASE("BuildLiteRtLmPreface — no ToolChoice → empty extra_context") {
    ck_core::ExecutionSettings settings;
    std::vector<ck_core::ChatMessage> history = {makeMsg(ck_core::ChatRole::USER, "hi")};
    auto preface = ck_lm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);
    REQUIRE(jp.extra_context.is_object());
    CHECK(!jp.extra_context.contains("tool_choice"));
  }

  TEST_CASE("BuildLiteRtLmPreface — tools emitted as {type:function,function:{...}} for Gemma4") {
    ck_core::ToolParameter locParam;
    locParam.name = "location";
    locParam.description = "City name";
    locParam.type = ck_core::ToolParameterType::STRING;
    locParam.required = true;

    ck_core::ToolDefinition weatherTool;
    weatherTool.name = "get_weather";
    weatherTool.description = "Gets weather.";
    weatherTool.parameters = {locParam};

    ck_core::ExecutionSettings settings;
    settings.tools = {weatherTool};

    std::vector<ck_core::ChatMessage> history = {makeMsg(ck_core::ChatRole::USER, "hi")};
    auto preface = ck_lm::BuildLiteRtLmPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);

    REQUIRE(jp.tools.is_array());
    REQUIRE(jp.tools.size() == 1);
    const auto& tool = jp.tools[0];
    CHECK(tool["type"] == "function");
    REQUIRE(tool["function"].is_object());
    CHECK(tool["function"]["name"] == "get_weather");
    CHECK(tool["function"]["description"] == "Gets weather.");
    CHECK(tool["function"]["parameters"]["properties"]["location"]["type"] == "string");
  }
}

#endif  // CK_WITH_LITERTLM
