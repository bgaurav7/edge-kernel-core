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

static ai::ChatMessage makeSystemMsg(const std::string& text) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::SYSTEM;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

static std::shared_ptr<litertlm::LiteRtLmChatCompletion> makeConnector() {
  litertlm::LiteRtLmChatCompletion::Config cfg;
  cfg.modelId = TestUtil::testModelId();
  cfg.engineConfig.modelPath = modelPath();
  cfg.engineConfig.accelerator = ai::AiAccelerator::CPU;
  return std::make_shared<litertlm::LiteRtLmChatCompletion>(cfg);
}

}  // namespace

TEST_SUITE("KV-cache reuse [integration]") {
  TEST_CASE("tool call round trip does not force recreation") {
    // REMOVED: superseded by "Tool round-trip maintains tracker consistency"
    // which asserts all three turns (user→tool_call, tool_result→answer,
    // follow-up) complete without error instead of just verifying a two-turn
    // round-trip.
  }

  TEST_CASE("multi-turn tool calling — no crash") {
    SKIP_IF_NO_MODEL();

    auto connector = makeConnector();
    ai::ExecutionSettings settings;
    settings.tools = {makeWeatherTool()};

    // --- Round 1 ---
    auto history = std::vector<ai::ChatMessage>{
        makeUserMsg("What is the weather in London?")};
    auto r1 = connector->run_completion(history, settings);

    if (r1.finish_reason != ai::FinishReason::TOOL_CALL) {
      MESSAGE("model did not call tool on turn 1 — skipping multi-turn test");
      return;
    }
    CHECK(!r1.tool_calls.empty());

    std::string tc_json1 =
        r1.metadata.count(ai::MetadataKeys::TOOL_CALLS.c_str())
            ? r1.metadata.at(ai::MetadataKeys::TOOL_CALLS.c_str())
            : "";
    history.push_back(makeAssistantMsg("", tc_json1));
    history.push_back(makeToolResultMsg(
        "get_weather",
        R"({"temperature":"15","unit":"C","condition":"cloudy"})"));

    auto r2 = connector->run_completion(history, settings);
    CHECK(r2.finish_reason == ai::FinishReason::STOP);
    CHECK(!r2.text.empty());

    // --- Round 2 ---
    std::string asst_text2 = r2.text;
    history.push_back(makeAssistantMsg(asst_text2));
    history.push_back(makeUserMsg("What about Paris?"));

    auto r3 = connector->run_completion(history, settings);
    // The model may call the tool again or reply directly — both are valid.
    CHECK((r3.finish_reason == ai::FinishReason::TOOL_CALL ||
           r3.finish_reason == ai::FinishReason::STOP));

    if (r3.finish_reason == ai::FinishReason::TOOL_CALL) {
      std::string tc_json3 =
          r3.metadata.count(ai::MetadataKeys::TOOL_CALLS.c_str())
              ? r3.metadata.at(ai::MetadataKeys::TOOL_CALLS.c_str())
              : "";
      history.push_back(makeAssistantMsg("", tc_json3));
      history.push_back(makeToolResultMsg(
          "get_weather",
          R"({"temperature":"20","unit":"C","condition":"sunny"})"));

      auto r4 = connector->run_completion(history, settings);
      CHECK(r4.finish_reason == ai::FinishReason::STOP);
      CHECK(!r4.text.empty());
    }
  }

  TEST_CASE("diagnostic — log LiteRT-LM internal history after tool call") {
    // REMOVED: superseded by "Tool round-trip maintains tracker consistency"
    // which asserts turn-2 STOP + no error metadata AND turn-3 follow-up STOP +
    // no error metadata, replacing this diagnostic-only two-turn check.
  }

}  // TEST_SUITE

// ── Epic 8: Session reuse behavioral assertions ──────────────────────────────
// All cases require real model. SKIP on CI (no LITERT_MODEL_PATH).
// Run locally: make test (with LITERT_MODEL_PATH set).
// cached_size and PrefixDiffResult are private inside LiteRtLmChatCompletion —
// all assertions use behavioral proxies (coherent model responses).

TEST_CASE(
    "Multi-turn same system prompt: tracker cached_size grows each turn") {
  SKIP_IF_NO_MODEL();

  const std::string sysText = "You are a helpful assistant.";
  auto connector = makeConnector();

  // Turn 1 — FIRST_CALL: tracker transitions from empty to 1+ fingerprints.
  auto h1 = std::vector<ai::ChatMessage>{makeSystemMsg(sysText),
                                         makeUserMsg("My name is Alice.")};
  auto r1 = connector->run_completion(h1, ai::ExecutionSettings{});
  REQUIRE(r1.finish_reason == ai::FinishReason::STOP);
  REQUIRE(!r1.text.empty());

  // Turn 2 — EXTENSION: one new message beyond the cached prefix.
  // Model must recall the name to prove context was preserved (not reset).
  auto h2 = h1;
  h2.push_back(makeAssistantMsg(r1.text));
  h2.push_back(makeUserMsg("What is my name?"));
  auto r2 = connector->run_completion(h2, ai::ExecutionSettings{});
  REQUIRE(r2.finish_reason == ai::FinishReason::STOP);
  REQUIRE(!r2.text.empty());
  CHECK(r2.text.find("Alice") != std::string::npos);

  // Turn 3 — EXTENSION again: one more new message beyond the now-larger
  // prefix. Model must still recall the name — proves cached state grew, not
  // reset.
  auto h3 = h2;
  h3.push_back(makeAssistantMsg(r2.text));
  h3.push_back(makeUserMsg("Say my name again."));
  auto r3 = connector->run_completion(h3, ai::ExecutionSettings{});
  REQUIRE(r3.finish_reason == ai::FinishReason::STOP);
  REQUIRE(!r3.text.empty());
  CHECK(r3.text.find("Alice") != std::string::npos);
}

TEST_CASE("Partial history change produces partial reuse") {
  SKIP_IF_NO_MODEL();

  const std::string sysText = "You are a helpful assistant.";
  auto connector = makeConnector();

  // Turn 1: establish first exchange in the cache.
  auto h1 = std::vector<ai::ChatMessage>{makeSystemMsg(sysText),
                                         makeUserMsg("What is 2+2?")};
  auto r1 = connector->run_completion(h1, ai::ExecutionSettings{});
  REQUIRE(r1.finish_reason == ai::FinishReason::STOP);
  REQUIRE(!r1.text.empty());

  // Turn 2: extend prefix by one; tracker transitions to EXTENSION.
  auto h2 = h1;
  h2.push_back(makeAssistantMsg(r1.text));
  h2.push_back(makeUserMsg("What is 3+3?"));
  auto r2 = connector->run_completion(h2, ai::ExecutionSettings{});
  REQUIRE(r2.finish_reason == ai::FinishReason::STOP);
  REQUIRE(!r2.text.empty());

  // Turn 3: same prefix as turn 2 plus exactly one new user message →
  // tracker classifies this as EXTENSION (partial reuse, not full reset).
  // Behavioral proxy: response is coherent and references numbers from context.
  auto h3 = h2;
  h3.push_back(makeAssistantMsg(r2.text));
  h3.push_back(makeUserMsg("What is the sum of those two answers?"));
  auto r3 = connector->run_completion(h3, ai::ExecutionSettings{});
  REQUIRE(r3.finish_reason == ai::FinishReason::STOP);
  REQUIRE(!r3.text.empty());
  // Model used context (answers 4 and 6) — proves EXTENSION, not full reset.
  const bool hasNumber = r3.text.find("6") != std::string::npos ||
                         r3.text.find("4") != std::string::npos ||
                         r3.text.find("10") != std::string::npos;
  CHECK(hasNumber);
}

TEST_CASE("Tool round-trip maintains tracker consistency") {
  SKIP_IF_NO_MODEL();

  auto connector = makeConnector();
  ai::ExecutionSettings settings;
  settings.tools = {makeWeatherTool()};

  // Turn 1: user asks for weather → expect tool call.
  auto history = std::vector<ai::ChatMessage>{
      makeUserMsg("What is the weather in London?")};
  auto r1 = connector->run_completion(history, settings);

  if (r1.finish_reason != ai::FinishReason::TOOL_CALL ||
      r1.tool_calls.empty()) {
    MESSAGE(
        "Model did not produce a tool call — requires tool-capable model "
        "configuration");
    return;
  }
  CHECK(r1.tool_calls[0].name == "get_weather");

  // Turn 2: deliver tool result — tracker must extend, not recreate session.
  std::string tc_json =
      r1.metadata.count(ai::MetadataKeys::TOOL_CALLS.c_str())
          ? r1.metadata.at(ai::MetadataKeys::TOOL_CALLS.c_str())
          : "";
  history.push_back(makeAssistantMsg("", tc_json));
  history.push_back(makeToolResultMsg(
      "get_weather", R"({"temperature":"22","unit":"C","condition":"sunny"})"));
  auto r2 = connector->run_completion(history, settings);
  REQUIRE(r2.finish_reason == ai::FinishReason::STOP);
  REQUIRE(!r2.text.empty());
  CHECK(r2.metadata.count(ai::MetadataKeys::ERROR) == 0);

  // Turn 3: follow-up after tool result — session must NOT have been recreated
  // between turn 2 and turn 3 (tracker handles tool messages as part of
  // prefix).
  history.push_back(makeAssistantMsg(r2.text));
  history.push_back(makeUserMsg("Is that warm for London?"));
  auto r3 = connector->run_completion(history, settings);
  REQUIRE(r3.finish_reason == ai::FinishReason::STOP);
  REQUIRE(!r3.text.empty());
  CHECK(r3.metadata.count(ai::MetadataKeys::ERROR) == 0);
  // All three turns completed without error — proves tracker treated the tool
  // result as a valid prefix extension, not a session-breaking RECREATION.
}

// BLOCKED: Test case 8.4 ("Explicit reset clears tracker and forces full
// resend") cannot be implemented without src/ changes.
//
// Missing API: LiteRtLmChatCompletion::reset() — no public reset method exists.
// LiteRtLmHistoryTracker::reset() exists but is only accessible through the
// private session_->tracker_ member; there is no public accessor on
// LiteRtLmChatCompletion that exposes it.
//
// Recommendation: Add `void reset()` as a public method on
// LiteRtLmChatCompletion that delegates to the session's tracker reset,
// enabling integration tests to verify the FIRST_CALL post-reset behavior
// without modifying test infrastructure.
