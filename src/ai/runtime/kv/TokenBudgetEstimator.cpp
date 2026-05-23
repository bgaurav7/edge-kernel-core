#include "TokenBudgetEstimator.h"

#include <cortexkernel/core/ai/ContentPart.h>

namespace cortexkernel::core::ai::runtime {

namespace ai = ::cortexkernel::core::ai;

int TokenBudgetEstimator::estimatePrefill(
    const std::vector<ai::ChatMessage>& history) {
  int total = 0;
  for (const auto& msg : history) {
    total += estimateMessage(msg);
  }
  return total;
}

int TokenBudgetEstimator::estimateMessage(const ai::ChatMessage& msg) {
  int tokens = kMessageOverhead;
  for (const auto& part : msg.parts) {
    switch (part.type) {
      case ai::ContentPartType::TEXT:
        tokens += estimateText(part.text.value_or(""));
        break;
      case ai::ContentPartType::IMAGE:
        tokens += kImageTokens;
        break;
      case ai::ContentPartType::AUDIO:
        tokens += kAudioTokens;
        break;
      default:
        break;
    }
  }
  return tokens;
}

int TokenBudgetEstimator::estimateText(const std::string& text) {
  if (text.empty()) return 0;
  // Ceiling division — over-estimate is safer than under-estimate.
  return (static_cast<int>(text.size()) + kCharsPerToken - 1) / kCharsPerToken;
}

bool TokenBudgetEstimator::exceedsBudget(
    const std::vector<ai::ChatMessage>& history, int budget) {
  return estimatePrefill(history) > effectiveBudget(budget);
}

int TokenBudgetEstimator::effectiveBudget(int override_budget) {
  return override_budget > 0 ? override_budget : kSafePrefillBudget;
}

int TokenBudgetEstimator::effectiveBudget(int override_budget,
                                            int context_window_tokens) {
  if (override_budget > 0) return override_budget;
  if (context_window_tokens > kDecodeReserve)
    return context_window_tokens - kDecodeReserve;
  return kSafePrefillBudget;
}

}  // namespace cortexkernel::core::ai::runtime
