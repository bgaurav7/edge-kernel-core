#include <doctest/doctest.h>
#include "testutil/ModelGuard.h"
#include "testutil/ConnectorTestFixture.h"

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmTokenEstimator.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmHistoryOverflowPolicy.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>
#include <com/cortexswarm/cortexkernel/core/FinishReason.h>

#include <memory>
#include <string>
#include <vector>

namespace {

namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_ai = com::cortexswarm::cortexkernel::ai::litertlm;
namespace ck_lm = cortexkernel::litertlm;

static ck_core::ChatMessage makeUser(const std::string& text) {
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  part.text = text;
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::USER;
  msg.parts = {part};
  return msg;
}

static ck_core::ChatMessage makeAssistant(const std::string& text) {
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  part.text = text;
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::ASSISTANT;
  msg.parts = {part};
  return msg;
}

// Build a history whose estimated token count exceeds the given budget.
static std::vector<ck_core::ChatMessage> makeOverBudgetHistory(int budget) {
  std::vector<ck_core::ChatMessage> history;
  // Add turns until we exceed budget; each turn costs ~52 tokens (50-char text + overhead).
  while (ck_lm::LiteRtLmTokenEstimator::estimatePrefill(history) <= budget) {
    std::string text(200, 'x');  // 200 chars → 50 tokens + 2 overhead = 52
    history.push_back(makeUser(text));
    history.push_back(makeAssistant(text));
  }
  return history;
}

static std::shared_ptr<ck_lm::LiteRtLmChatCompletion> makeConnector(
    ck_ai::LiteRtLmHistoryOverflowPolicy policy, int maxTokens = 0) {
  ck_lm::LiteRtLmChatCompletion::Config cfg;
  cfg.modelId = TestUtil::testModelId();
  cfg.engineConfig.modelPath = std::string(std::getenv("LITERT_MODEL_PATH") ? std::getenv("LITERT_MODEL_PATH") : "");
  cfg.engineConfig.accelerator = ck_ai::LiteRtLmAccelerator::CPU;
  cfg.engineConfig.historyOverflowPolicy = policy;
  cfg.engineConfig.maxHistoryTokens = maxTokens;
  return std::make_shared<ck_lm::LiteRtLmChatCompletion>(cfg);
}

}  // namespace

TEST_SUITE("BudgetGuard [integration]") {

  TEST_CASE("STOP policy: over-budget returns structured error, no crash") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector(ck_ai::LiteRtLmHistoryOverflowPolicy::STOP);

    int budget = ck_lm::LiteRtLmTokenEstimator::kSafePrefillBudget;
    auto history = makeOverBudgetHistory(budget);
    // Verify the history we built actually exceeds budget.
    REQUIRE(ck_lm::LiteRtLmTokenEstimator::estimatePrefill(history) > budget);

    auto result = connector->run_completion(history, ck_core::ExecutionSettings{});
    CHECK(result.finish_reason == ck_core::FinishReason::OTHER);
    CHECK(result.metadata.count("error") > 0);
    CHECK(result.metadata.count("estimatedTokens") > 0);
    CHECK(result.metadata.count("budget") > 0);
    CHECK(result.metadata.count("hint") > 0);
  }

  TEST_CASE("TRUNCATE_MIDDLE policy: over-budget history succeeds") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector(ck_ai::LiteRtLmHistoryOverflowPolicy::TRUNCATE_MIDDLE);

    int budget = ck_lm::LiteRtLmTokenEstimator::kSafePrefillBudget;
    auto history = makeOverBudgetHistory(budget);
    history.push_back(makeUser("Say hello."));

    auto result = connector->run_completion(history, ck_core::ExecutionSettings{});
    INFO("TRUNCATE_MIDDLE output: '", result.text, "'");
    CHECK(result.finish_reason == ck_core::FinishReason::STOP);
    CHECK(!result.text.empty());
    CHECK(result.metadata.count("truncated") > 0);
    CHECK(result.metadata["truncated"] == "true");
    CHECK(result.metadata.count("droppedTurns") > 0);
  }

  TEST_CASE("Normal query: no budget overhead, no truncation metadata") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector(ck_ai::LiteRtLmHistoryOverflowPolicy::STOP);

    auto result = connector->run_completion(
        {makeUser("What is 2 + 2?")}, ck_core::ExecutionSettings{});
    INFO("normal query output: '", result.text, "'");
    CHECK(result.finish_reason == ck_core::FinishReason::STOP);
    CHECK(!result.text.empty());
    CHECK(result.metadata.count("truncated") == 0);
    CHECK(result.metadata.count("error") == 0);
  }

  TEST_CASE("ROLLING_WINDOW policy: 10-turn session stays stable") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector(ck_ai::LiteRtLmHistoryOverflowPolicy::ROLLING_WINDOW);

    std::vector<ck_core::ChatMessage> history;
    for (int i = 0; i < 10; ++i) {
      history.push_back(makeUser("Turn " + std::to_string(i + 1) + ". Say OK."));
      auto result = connector->run_completion(history, ck_core::ExecutionSettings{});
      INFO("turn ", i + 1, " output: '", result.text, "'");
      CHECK(result.finish_reason == ck_core::FinishReason::STOP);
      CHECK(!result.text.empty());
      history.push_back(makeAssistant(result.text));
    }
  }

  TEST_CASE("Custom maxHistoryTokens: STOP triggers at custom budget") {
    SKIP_IF_NO_MODEL();
    int custom_budget = 20;
    auto connector = makeConnector(ck_ai::LiteRtLmHistoryOverflowPolicy::STOP, custom_budget);

    // Single user message with > 20 tokens of text.
    std::string text(200, 'x');  // 200 chars → 50 text tokens + 2 overhead = 52
    auto result = connector->run_completion({makeUser(text)}, ck_core::ExecutionSettings{});
    CHECK(result.finish_reason == ck_core::FinishReason::OTHER);
    CHECK(result.metadata.count("error") > 0);
    CHECK(result.metadata.count("budget") > 0);
    CHECK(result.metadata["budget"] == std::to_string(custom_budget));
  }

}  // TEST_SUITE
