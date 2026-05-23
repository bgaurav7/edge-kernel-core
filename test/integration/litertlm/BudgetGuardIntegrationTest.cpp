#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/ErrorMessages.h>
#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ContentPart.h>
#include <cortexkernel/core/ai/ExecutionSettings.h>
#include <cortexkernel/core/ai/FinishReason.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/MetadataValues.h>
#include <doctest/doctest.h>

#include <memory>
#include <string>
#include <vector>

#include "LiteRtLmChatCompletion.h"
#include "ai/runtime/kv/TokenBudgetEstimator.h"
#include "testutil/ConnectorTestFixture.h"
#include "testutil/ModelGuard.h"

namespace runtime = ::cortexkernel::core::ai::runtime;

namespace {

namespace ai = ::cortexkernel::core::ai;
namespace litertlm = ::cortexkernel::litertlm;

static ai::ChatMessage makeUser(const std::string& text) {
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  msg.parts = {part};
  return msg;
}

static ai::ChatMessage makeAssistant(const std::string& text) {
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::ASSISTANT;
  msg.parts = {part};
  return msg;
}

// Build a history whose estimated token count exceeds the given budget.
static std::vector<ai::ChatMessage> makeOverBudgetHistory(int budget) {
  std::vector<ai::ChatMessage> history;
  // Add turns until we exceed budget; each turn costs ~52 tokens (50-char text
  // + overhead).
  while (runtime::TokenBudgetEstimator::estimatePrefill(history) <= budget) {
    std::string text(200, 'x');  // 200 chars → 50 tokens + 2 overhead = 52
    history.push_back(makeUser(text));
    history.push_back(makeAssistant(text));
  }
  return history;
}

static std::shared_ptr<litertlm::LiteRtLmChatCompletion> makeConnector(
    ai::AiHistoryOverflowPolicy policy, int maxTokens = 0) {
  litertlm::LiteRtLmChatCompletion::Config cfg;
  cfg.modelId = TestUtil::testModelId();
  cfg.engineConfig.modelPath = std::string(
      std::getenv("LITERT_MODEL_PATH") ? std::getenv("LITERT_MODEL_PATH") : "");
  cfg.engineConfig.accelerator = ai::AiAccelerator::CPU;
  cfg.engineConfig.historyOverflowPolicy = policy;
  cfg.engineConfig.maxHistoryTokens = maxTokens;
  return std::make_shared<litertlm::LiteRtLmChatCompletion>(cfg);
}

}  // namespace

TEST_SUITE("BudgetGuard [integration]") {
  TEST_CASE("STOP policy: over-budget returns error, no crash") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector(ai::AiHistoryOverflowPolicy::STOP);

    int budget = runtime::TokenBudgetEstimator::kSafePrefillBudget;
    auto history = makeOverBudgetHistory(budget);
    // Verify the history we built actually exceeds budget.
    REQUIRE(runtime::TokenBudgetEstimator::estimatePrefill(history) >
            budget);

    auto result = connector->run_completion(history, ai::ExecutionSettings{});
    CHECK(result.finish_reason == ai::FinishReason::OTHER);
    CHECK(result.metadata.count(ai::MetadataKeys::ERROR) > 0);
    CHECK(result.metadata.at(ai::MetadataKeys::ERROR) ==
          ai::ErrorMessages::KV_CACHE_BUDGET_EXCEEDED);
  }

  TEST_CASE("TRUNCATE_MIDDLE policy: over-budget history succeeds") {
    SKIP_IF_NO_MODEL();
    auto connector =
        makeConnector(ai::AiHistoryOverflowPolicy::TRUNCATE_MIDDLE);

    int budget = runtime::TokenBudgetEstimator::kSafePrefillBudget;
    auto history = makeOverBudgetHistory(budget);
    history.push_back(makeUser("Say hello."));

    auto result = connector->run_completion(history, ai::ExecutionSettings{});
    INFO("TRUNCATE_MIDDLE output: '", result.text, "'");
    CHECK(result.finish_reason == ai::FinishReason::STOP);
    CHECK(!result.text.empty());
    CHECK(result.metadata.count(ai::MetadataKeys::TRUNCATED) > 0);
    CHECK(result.metadata.at(ai::MetadataKeys::TRUNCATED) ==
          ai::MetadataValues::VALUE_TRUE);
  }

  TEST_CASE("Normal query: no budget overhead, no truncation metadata") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector(ai::AiHistoryOverflowPolicy::STOP);

    auto result = connector->run_completion({makeUser("What is 2 + 2?")},
                                            ai::ExecutionSettings{});
    INFO("normal query output: '", result.text, "'");
    CHECK(result.finish_reason == ai::FinishReason::STOP);
    CHECK(!result.text.empty());
    CHECK(result.metadata.count(ai::MetadataKeys::TRUNCATED) == 0);
    CHECK(result.metadata.count(ai::MetadataKeys::ERROR) == 0);
  }

  TEST_CASE("ROLLING_WINDOW policy: 10-turn session stays stable") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector(ai::AiHistoryOverflowPolicy::ROLLING_WINDOW);

    std::vector<ai::ChatMessage> history;
    for (int i = 0; i < 10; ++i) {
      history.push_back(
          makeUser("Turn " + std::to_string(i + 1) + ". Say OK."));
      auto result = connector->run_completion(history, ai::ExecutionSettings{});
      INFO("turn ", i + 1, " output: '", result.text, "'");
      CHECK(result.finish_reason == ai::FinishReason::STOP);
      CHECK(!result.text.empty());
      history.push_back(makeAssistant(result.text));
    }
  }

  TEST_CASE("Custom maxHistoryTokens: STOP triggers at custom budget") {
    SKIP_IF_NO_MODEL();
    int custom_budget = 20;
    auto connector =
        makeConnector(ai::AiHistoryOverflowPolicy::STOP, custom_budget);

    // Single user message with > 20 tokens of text.
    std::string text(200, 'x');  // 200 chars → 50 text tokens + 2 overhead = 52
    auto result =
        connector->run_completion({makeUser(text)}, ai::ExecutionSettings{});
    CHECK(result.finish_reason == ai::FinishReason::OTHER);
    CHECK(result.metadata.count(ai::MetadataKeys::ERROR) > 0);
    CHECK(result.metadata.at(ai::MetadataKeys::ERROR) ==
          ai::ErrorMessages::KV_CACHE_BUDGET_EXCEEDED);
  }

}  // TEST_SUITE
