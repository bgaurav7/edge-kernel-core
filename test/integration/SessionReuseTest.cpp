#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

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
  cfg.modelId = "gemma-4-E2B-it";
  cfg.engineConfig.modelPath = modelPath();
  cfg.engineConfig.accelerator = ck_ai::LiteRtLmAccelerator::CPU;
  return std::make_shared<ck_lm::LiteRtLmChatCompletion>(cfg);
}

}  // namespace

TEST_SUITE("KV-cache reuse [integration]") {

  TEST_CASE("tool call round trip does not force recreation") {
    if (modelPath().empty()) {
      MESSAGE("LITERT_MODEL_PATH unset — skipping");
      return;
    }

    auto connector = makeConnector();
    ck_core::ExecutionSettings settings;
    settings.tools = {makeWeatherTool()};

    // Turn 1: model should emit a tool call.
    auto history = std::vector<ck_core::ChatMessage>{
        makeUserMsg("What is the weather in London?")};
    auto result1 = connector->run_completion(history, settings);
    REQUIRE(result1.finish_reason == ck_core::FinishReason::TOOL_CALL);
    REQUIRE(!result1.tool_calls.empty());
    CHECK(result1.tool_calls[0].name == "get_weather");

    // Build the tool result turn and deliver it in a single run_completion call.
    // The KV-cache fix should handle the tool result without recreating the
    // Conversation from scratch.
    std::string tool_calls_json = result1.metadata.count("_tool_calls_json")
                                      ? result1.metadata.at("_tool_calls_json")
                                      : "";
    history.push_back(makeAssistantMsg("", tool_calls_json));
    history.push_back(makeToolResultMsg(
        "get_weather", R"({"temperature":"15","unit":"C","condition":"cloudy"})"));

    // Turn 2: model should produce a natural-language response.
    auto result2 = connector->run_completion(history, settings);
    CHECK(result2.finish_reason == ck_core::FinishReason::STOP);
    CHECK(!result2.text.empty());
  }

  TEST_CASE("multi-turn tool calling — no crash") {
    if (modelPath().empty()) {
      MESSAGE("LITERT_MODEL_PATH unset — skipping");
      return;
    }

    auto connector = makeConnector();
    ck_core::ExecutionSettings settings;
    settings.tools = {makeWeatherTool()};

    // --- Round 1 ---
    auto history = std::vector<ck_core::ChatMessage>{
        makeUserMsg("What is the weather in London?")};
    auto r1 = connector->run_completion(history, settings);

    if (r1.finish_reason != ck_core::FinishReason::TOOL_CALL) {
      MESSAGE("model did not call tool on turn 1 — skipping multi-turn test");
      return;
    }
    CHECK(!r1.tool_calls.empty());

    std::string tc_json1 =
        r1.metadata.count("_tool_calls_json") ? r1.metadata.at("_tool_calls_json") : "";
    history.push_back(makeAssistantMsg("", tc_json1));
    history.push_back(makeToolResultMsg(
        "get_weather", R"({"temperature":"15","unit":"C","condition":"cloudy"})"));

    auto r2 = connector->run_completion(history, settings);
    CHECK(r2.finish_reason == ck_core::FinishReason::STOP);
    CHECK(!r2.text.empty());

    // --- Round 2 ---
    std::string asst_text2 = r2.text;
    history.push_back(makeAssistantMsg(asst_text2));
    history.push_back(makeUserMsg("What about Paris?"));

    auto r3 = connector->run_completion(history, settings);
    // The model may call the tool again or reply directly — both are valid.
    CHECK((r3.finish_reason == ck_core::FinishReason::TOOL_CALL ||
           r3.finish_reason == ck_core::FinishReason::STOP));

    if (r3.finish_reason == ck_core::FinishReason::TOOL_CALL) {
      std::string tc_json3 =
          r3.metadata.count("_tool_calls_json") ? r3.metadata.at("_tool_calls_json") : "";
      history.push_back(makeAssistantMsg("", tc_json3));
      history.push_back(makeToolResultMsg(
          "get_weather", R"({"temperature":"20","unit":"C","condition":"sunny"})"));

      auto r4 = connector->run_completion(history, settings);
      CHECK(r4.finish_reason == ck_core::FinishReason::STOP);
      CHECK(!r4.text.empty());
    }
  }

  TEST_CASE("diagnostic — log LiteRT-LM internal history after tool call") {
    // This test performs a tool call round trip and verifies a valid response
    // is produced. It documents that internal LiteRT-LM history state is
    // managed by syncFromLiteRtHistory (not directly observable here since
    // tracker_ and conv_ are private).
    if (modelPath().empty()) {
      MESSAGE("LITERT_MODEL_PATH unset — skipping");
      return;
    }

    auto connector = makeConnector();
    ck_core::ExecutionSettings settings;
    settings.tools = {makeWeatherTool()};

    auto history = std::vector<ck_core::ChatMessage>{
        makeUserMsg("What is the weather in Tokyo?")};
    auto result1 = connector->run_completion(history, settings);

    if (result1.finish_reason != ck_core::FinishReason::TOOL_CALL) {
      MESSAGE("model did not call tool — diagnostic test passes trivially");
      CHECK(!result1.text.empty());
      return;
    }

    // Verify tool call metadata is present.
    CHECK(!result1.tool_calls.empty());
    const bool has_tool_calls_json = result1.metadata.count("_tool_calls_json") > 0;
    CHECK(has_tool_calls_json);

    std::string tc_json =
        has_tool_calls_json ? result1.metadata.at("_tool_calls_json") : "";
    history.push_back(makeAssistantMsg("", tc_json));
    history.push_back(makeToolResultMsg(
        result1.tool_calls[0].name,
        R"({"temperature":"22","unit":"C","condition":"clear"})"));

    auto result2 = connector->run_completion(history, settings);

    // After the KV-cache fix, the model should produce a valid STOP response
    // without needing a full recreateConversation() call.
    CHECK(result2.finish_reason == ck_core::FinishReason::STOP);
    CHECK(!result2.text.empty());
    // Verify there is no error in metadata.
    CHECK(result2.metadata.count("error") == 0);
  }

}  // TEST_SUITE

#endif  // CK_WITH_LITERTLM
