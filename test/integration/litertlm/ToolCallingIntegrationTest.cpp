#include <doctest/doctest.h>
#include "testutil/ModelGuard.h"
#include "testutil/ConnectorTestFixture.h"

#include "LiteRtLmChatCompletion.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>
#include <com/cortexswarm/cortexkernel/core/FinishReason.h>
#include <com/cortexswarm/cortexkernel/core/ToolCall.h>
#include <com/cortexswarm/cortexkernel/core/ToolChoice.h>
#include <com/cortexswarm/cortexkernel/core/ToolChoiceMode.h>
#include <com/cortexswarm/cortexkernel/core/ToolDefinition.h>
#include <com/cortexswarm/cortexkernel/core/ToolParameter.h>
#include <com/cortexswarm/cortexkernel/core/ToolParameterType.h>
#include <com/cortexswarm/cortexkernel/core/ToolResult.h>

#include <cstdlib>
#include <string>

namespace {

namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_ai = com::cortexswarm::cortexkernel::ai::litertlm;
namespace ck_lm = cortexkernel::litertlm;

static std::string modelPath() {
  const char* p = std::getenv("LITERT_MODEL_PATH");
  return p ? std::string(p) : "";
}

static ck_core::ChatMessage makeUserMsg(const std::string& text) {
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::USER;
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

static ck_core::ChatMessage makeAssistantMsg(const std::string& text,
                                             const std::string& tool_calls_json = "") {
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::ASSISTANT;
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  if (!tool_calls_json.empty()) {
    msg.metadata["_tool_calls_json"] = tool_calls_json;
  }
  return msg;
}

static ck_core::ChatMessage makeToolResultMsg(const std::string& name,
                                              const std::string& result,
                                              bool is_error = false) {
  ck_core::ToolResult tr;
  tr.name = name;
  tr.result = result;
  tr.is_error = is_error;
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::TOOL;
  msg.tool_results = {tr};
  return msg;
}

static ck_core::ToolDefinition makeWeatherTool() {
  ck_core::ToolParameter locParam;
  locParam.name = "location";
  locParam.description = "City name, e.g. London";
  locParam.type = ck_core::ToolParameterType::STRING;
  locParam.required = true;

  ck_core::ToolDefinition tool;
  tool.name = "get_weather";
  tool.description = "Returns current weather for a city.";
  tool.parameters = {locParam};
  return tool;
}

static std::shared_ptr<ck_lm::LiteRtLmChatCompletion> makeConnector() {
  ck_lm::LiteRtLmChatCompletion::Config cfg;
  cfg.modelId = TestUtil::testModelId();
  cfg.engineConfig.modelPath = modelPath();
  cfg.engineConfig.accelerator = ck_ai::LiteRtLmAccelerator::CPU;
  return std::make_shared<ck_lm::LiteRtLmChatCompletion>(cfg);
}

}  // namespace

TEST_SUITE("ToolCalling [integration]") {

  TEST_CASE("full round trip — model calls get_weather, receives result, replies") {
    SKIP_IF_NO_MODEL();

    auto connector = makeConnector();
    ck_core::ExecutionSettings settings;
    settings.tools = {makeWeatherTool()};

    // Turn 1: model should emit a tool call
    auto history = std::vector<ck_core::ChatMessage>{
        makeUserMsg("What is the weather in London?")};
    auto result1 = connector->run_completion(history, settings);
    INFO("turn1 finish_reason: ", static_cast<int>(result1.finish_reason));
    INFO("turn1 text: '", result1.text, "'");
    INFO("turn1 tool_calls count: ", result1.tool_calls.size());
    if (result1.finish_reason != ck_core::FinishReason::TOOL_CALL) {
      // Tool calling is instruction-following quality — strong for Gemma4, weak for Qwen3-0.6B
      WARN_MESSAGE(false, "model did not emit TOOL_CALL — skipping round-trip assertions");
      return;
    }
    REQUIRE(!result1.tool_calls.empty());
    const auto& call = result1.tool_calls[0];
    INFO("tool call name: '", call.name, "'");
    CHECK(call.name == "get_weather");

    // Synthesize assistant + tool result turns
    std::string tool_calls_json = result1.metadata.count("_tool_calls_json")
                                      ? result1.metadata.at("_tool_calls_json")
                                      : "";
    history.push_back(makeAssistantMsg("", tool_calls_json));
    history.push_back(makeToolResultMsg("get_weather",
                                        R"({"temperature":"15","unit":"C","condition":"cloudy"})"));

    // Turn 2: model should produce natural language using the tool result
    auto result2 = connector->run_completion(history, settings);
    INFO("turn2 output: '", result2.text, "'");
    CHECK(result2.finish_reason == ck_core::FinishReason::STOP);
    CHECK(!result2.text.empty());
  }

  TEST_CASE("tool result is_error — model gracefully handles error response") {
    SKIP_IF_NO_MODEL();

    auto connector = makeConnector();
    ck_core::ExecutionSettings settings;
    settings.tools = {makeWeatherTool()};

    auto history = std::vector<ck_core::ChatMessage>{
        makeUserMsg("What is the weather in London?")};
    auto result1 = connector->run_completion(history, settings);
    if (result1.finish_reason != ck_core::FinishReason::TOOL_CALL) {
      MESSAGE("model did not call tool — skipping error test");
      return;
    }

    std::string tool_calls_json = result1.metadata.count("_tool_calls_json")
                                      ? result1.metadata.at("_tool_calls_json")
                                      : "";
    history.push_back(makeAssistantMsg("", tool_calls_json));
    history.push_back(makeToolResultMsg("get_weather", "Service unavailable", /*is_error=*/true));

    auto result2 = connector->run_completion(history, settings);
    INFO("error-path turn2 output: '", result2.text, "'");
    CHECK(result2.finish_reason == ck_core::FinishReason::STOP);
    CHECK(!result2.text.empty());
  }

  TEST_CASE("ToolChoice NONE — model produces text even when tools registered") {
    SKIP_IF_NO_MODEL();

    auto connector = makeConnector();
    ck_core::ExecutionSettings settings;
    settings.tools = {makeWeatherTool()};
    settings.tool_choice = ck_core::ToolChoice(ck_core::ToolChoiceMode::NONE);

    auto history = std::vector<ck_core::ChatMessage>{
        makeUserMsg("What is the weather in London?")};
    auto result = connector->run_completion(history, settings);
    INFO("ToolChoice NONE output: '", result.text, "'");
    CHECK(result.finish_reason == ck_core::FinishReason::STOP);
    CHECK(!result.text.empty());
  }
}
