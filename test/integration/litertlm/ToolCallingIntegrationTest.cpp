#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ContentPart.h>
#include <cortexkernel/core/ai/ExecutionSettings.h>
#include <cortexkernel/core/ai/FinishReason.h>
#include <cortexkernel/core/ai/ToolCall.h>
#include <cortexkernel/core/ai/ToolChoice.h>
#include <cortexkernel/core/ai/ToolDefinition.h>
#include <cortexkernel/core/ai/ToolCalling.h>
#include <cortexkernel/core/ai/ToolResult.h>
#include <doctest/doctest.h>

#include <cstdlib>
#include <string>

#include "LiteRtLmChatCompletion.h"
#include "testutil/ConnectorTestFixture.h"
#include "testutil/ModelGuard.h"

namespace {

namespace ai = ::cortexkernel::core::ai;
namespace litertlm = ::cortexkernel::litertlm;

static ai::ChatMessage makeUserMsg(const std::string& text) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

static ai::ToolDefinition makeWeatherTool() {
  ai::ToolParameter locParam;
  locParam.name = "location";
  locParam.description = "City name, e.g. London";
  locParam.type = ai::ToolParameterType::STRING;
  locParam.required = true;

  ai::ToolDefinition tool;
  tool.name = "get_weather";
  tool.description = "Returns current weather for a city.";
  tool.parameters = {locParam};
  return tool;
}

static ai::ToolResult makeWeatherResult(const std::string& json,
                                        bool is_error = false) {
  ai::ToolResult tr;
  tr.name = "get_weather";
  tr.result = json;
  tr.is_error = is_error;
  return tr;
}

static std::shared_ptr<litertlm::LiteRtLmChatCompletion> makeConnector() {
  return TestUtil::makeChatConnector();
}

}  // namespace

TEST_SUITE("ToolCalling [integration]") {
  TEST_CASE(
      "full round trip — model calls get_weather, receives result, replies") {
    SKIP_IF_NO_MODEL();

    auto connector = makeConnector();
    ai::ExecutionSettings settings;
    settings.tools = {makeWeatherTool()};

    auto history = std::vector<ai::ChatMessage>{
        makeUserMsg("What is the weather in London?")};
    auto result1 = connector->run_completion(history, settings);
    INFO("turn1 finish_reason: ", static_cast<int>(result1.finish_reason));
    INFO("turn1 text: '", result1.text, "'");
    INFO("turn1 tool_calls count: ", result1.tool_calls.size());
    if (result1.finish_reason != ai::FinishReason::TOOL_CALL) {
      WARN_MESSAGE(
          false,
          "model did not emit TOOL_CALL — skipping round-trip assertions");
      return;
    }
    REQUIRE(!result1.tool_calls.empty());
    const auto& call = result1.tool_calls[0];
    INFO("tool call name: '", call.name, "'");
    CHECK(call.name == "get_weather");

    auto result2 = connector->submit_tool_result(
        makeWeatherResult(
            R"({"temperature":"15","unit":"C","condition":"cloudy"})"),
        settings);
    INFO("turn2 output: '", result2.text, "'");
    CHECK(result2.finish_reason == ai::FinishReason::STOP);
    CHECK(!result2.text.empty());
  }

  TEST_CASE("tool result is_error — model gracefully handles error response") {
    SKIP_IF_NO_MODEL();

    auto connector = makeConnector();
    ai::ExecutionSettings settings;
    settings.tools = {makeWeatherTool()};

    auto history = std::vector<ai::ChatMessage>{
        makeUserMsg("What is the weather in London?")};
    auto result1 = connector->run_completion(history, settings);
    if (result1.finish_reason != ai::FinishReason::TOOL_CALL) {
      MESSAGE("model did not call tool — skipping error test");
      return;
    }

    auto result2 = connector->submit_tool_result(
        makeWeatherResult("Service unavailable", /*is_error=*/true), settings);
    INFO("error-path turn2 output: '", result2.text, "'");
    CHECK(result2.finish_reason == ai::FinishReason::STOP);
    CHECK(!result2.text.empty());
  }

  TEST_CASE(
      "ToolChoice NONE — model produces text even when tools registered") {
    SKIP_IF_NO_MODEL();

    auto connector = makeConnector();
    ai::ExecutionSettings settings;
    settings.tools = {makeWeatherTool()};
    settings.tool_choice = ai::ToolChoice(ai::ToolChoiceMode::NONE);

    auto history = std::vector<ai::ChatMessage>{
        makeUserMsg("What is the weather in London?")};
    auto result = connector->run_completion(history, settings);
    INFO("ToolChoice NONE output: '", result.text, "'");
    CHECK(result.finish_reason == ai::FinishReason::STOP);
    CHECK(!result.text.empty());
  }
}
