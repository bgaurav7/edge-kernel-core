#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ContentPart.h>
#include <cortexkernel/core/ai/ExecutionSettings.h>
#include <cortexkernel/core/ai/FinishReason.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/ToolCall.h>
#include <cortexkernel/core/ai/ToolChoice.h>
#include <cortexkernel/core/ai/ToolDefinition.h>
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

static std::string modelPath() {
  const char* p = std::getenv("LITERT_MODEL_PATH");
  return p ? std::string(p) : "";
}

static ai::ChatMessage makeUserMsg(const std::string& text) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

static ai::ChatMessage makeAssistantMsg(
    const std::string& text, const std::string& tool_calls_json = "") {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::ASSISTANT;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  if (!tool_calls_json.empty()) {
    msg.metadata[ai::MetadataKeys::TOOL_CALLS.c_str()] = tool_calls_json;
  }
  return msg;
}

static ai::ChatMessage makeToolResultMsg(const std::string& name,
                                         const std::string& result,
                                         bool is_error = false) {
  ai::ToolResult tr;
  tr.name = name;
  tr.result = result;
  tr.is_error = is_error;
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::TOOL;
  msg.tool_results = {tr};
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

static std::shared_ptr<litertlm::LiteRtLmChatCompletion> makeConnector() {
  litertlm::LiteRtLmChatCompletion::Config cfg;
  cfg.modelId = TestUtil::testModelId();
  cfg.engineConfig.modelPath = modelPath();
  cfg.engineConfig.accelerator = ai::AiAccelerator::CPU;
  return std::make_shared<litertlm::LiteRtLmChatCompletion>(cfg);
}

}  // namespace

TEST_SUITE("ToolCalling [integration]") {
  TEST_CASE(
      "full round trip — model calls get_weather, receives result, replies") {
    SKIP_IF_NO_MODEL();

    auto connector = makeConnector();
    ai::ExecutionSettings settings;
    settings.tools = {makeWeatherTool()};

    // Turn 1: model should emit a tool call
    auto history = std::vector<ai::ChatMessage>{
        makeUserMsg("What is the weather in London?")};
    auto result1 = connector->run_completion(history, settings);
    INFO("turn1 finish_reason: ", static_cast<int>(result1.finish_reason));
    INFO("turn1 text: '", result1.text, "'");
    INFO("turn1 tool_calls count: ", result1.tool_calls.size());
    if (result1.finish_reason != ai::FinishReason::TOOL_CALL) {
      // Tool calling is instruction-following quality — strong for Gemma4, weak
      // for Qwen3-0.6B
      WARN_MESSAGE(
          false,
          "model did not emit TOOL_CALL — skipping round-trip assertions");
      return;
    }
    REQUIRE(!result1.tool_calls.empty());
    const auto& call = result1.tool_calls[0];
    INFO("tool call name: '", call.name, "'");
    CHECK(call.name == "get_weather");

    // Synthesize assistant + tool result turns
    std::string tool_calls_json =
        result1.metadata.count(ai::MetadataKeys::TOOL_CALLS.c_str())
            ? result1.metadata.at(ai::MetadataKeys::TOOL_CALLS.c_str())
            : "";
    history.push_back(makeAssistantMsg("", tool_calls_json));
    history.push_back(makeToolResultMsg(
        "get_weather",
        R"({"temperature":"15","unit":"C","condition":"cloudy"})"));

    // Turn 2: model should produce natural language using the tool result
    auto result2 = connector->run_completion(history, settings);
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

    std::string tool_calls_json =
        result1.metadata.count(ai::MetadataKeys::TOOL_CALLS.c_str())
            ? result1.metadata.at(ai::MetadataKeys::TOOL_CALLS.c_str())
            : "";
    history.push_back(makeAssistantMsg("", tool_calls_json));
    history.push_back(makeToolResultMsg("get_weather", "Service unavailable",
                                        /*is_error=*/true));

    auto result2 = connector->run_completion(history, settings);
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
