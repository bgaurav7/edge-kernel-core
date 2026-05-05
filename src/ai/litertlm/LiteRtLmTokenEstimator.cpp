#include "LiteRtLmTokenEstimator.h"

#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>

namespace cortexkernel::litertlm {

namespace core = com::cortexswarm::cortexkernel::core;

int LiteRtLmTokenEstimator::estimatePrefill(
    const std::vector<core::ChatMessage>& history) {
  int total = 0;
  for (const auto& msg : history) {
    total += estimateMessage(msg);
  }
  return total;
}

int LiteRtLmTokenEstimator::estimateMessage(const core::ChatMessage& msg) {
  int tokens = kMessageOverhead;
  for (const auto& part : msg.parts) {
    switch (part.type) {
      case core::ContentPartType::TEXT:
        tokens += estimateText(part.text.value_or(""));
        break;
      case core::ContentPartType::IMAGE:
        tokens += kImageTokens;
        break;
      case core::ContentPartType::AUDIO:
        tokens += kAudioTokens;
        break;
      default:
        break;
    }
  }
  return tokens;
}

int LiteRtLmTokenEstimator::estimateText(const std::string& text) {
  if (text.empty()) return 0;
  // Ceiling division — over-estimate is safer than under-estimate.
  return (static_cast<int>(text.size()) + kCharsPerToken - 1) / kCharsPerToken;
}

bool LiteRtLmTokenEstimator::exceedsBudget(
    const std::vector<core::ChatMessage>& history, int budget) {
  return estimatePrefill(history) > effectiveBudget(budget);
}

int LiteRtLmTokenEstimator::effectiveBudget(int override_budget) {
  return override_budget > 0 ? override_budget : kSafePrefillBudget;
}

}  // namespace cortexkernel::litertlm
