#include "LiteRtLmHistoryTruncator.h"

#include <cortexkernel/core/ai/ContentPart.h>

#include "LiteRtLmMultimodalMapping.h"

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;

TruncationResult LiteRtLmHistoryTruncator::truncateMiddle(
    const std::vector<ai::ChatMessage>& history, int budget) {
  int current = LiteRtLmTokenEstimator::estimatePrefill(history);
  if (current <= budget) {
    return TruncationResult{history, 0, current, false};
  }

  std::vector<ai::ChatMessage> system_msgs;
  std::vector<ai::ChatMessage> turns;
  for (const auto& msg : history) {
    if (msg.role == ai::ChatRole::SYSTEM) {
      system_msgs.push_back(msg);
    } else {
      turns.push_back(msg);
    }
  }

  int system_cost = LiteRtLmTokenEstimator::estimatePrefill(system_msgs);
  int available = budget - system_cost;

  if (available <= 0) {
    // System messages alone exceed budget — keep last turn as minimum.
    std::vector<ai::ChatMessage> minimal = system_msgs;
    if (!turns.empty()) minimal.push_back(turns.back());
    return TruncationResult{minimal, static_cast<int>(turns.size()) - 1,
                            LiteRtLmTokenEstimator::estimatePrefill(minimal),
                            true};
  }

  std::vector<ai::ChatMessage> candidates = turns;
  int dropped = 0;

  // Phase 1: drop oldest image-containing turns first — high-value drops (256+
  // tokens).
  for (int i = 0;
       i < static_cast<int>(candidates.size()) - 1 &&
       LiteRtLmTokenEstimator::estimatePrefill(candidates) > available;) {
    if (containsImage(candidates[i])) {
      candidates.erase(candidates.begin() + i);
      dropped++;
    } else {
      i++;
    }
  }

  // Phase 2: drop oldest turns regardless of type until budget satisfied.
  while (candidates.size() > 1 &&
         LiteRtLmTokenEstimator::estimatePrefill(candidates) > available) {
    candidates.erase(candidates.begin());
    dropped++;
  }

  std::vector<ai::ChatMessage> result = system_msgs;
  result.insert(result.end(), candidates.begin(), candidates.end());

  return TruncationResult{result, dropped,
                          LiteRtLmTokenEstimator::estimatePrefill(result),
                          dropped > 0};
}

TruncationResult LiteRtLmHistoryTruncator::rollingWindow(
    const std::vector<ai::ChatMessage>& history, int budget) {
  return truncateMiddle(history, budget);
}

bool LiteRtLmHistoryTruncator::containsImage(const ai::ChatMessage& msg) {
  return LiteRtLmMultimodalMapping::containsImage(msg.parts);
}

}  // namespace cortexkernel::litertlm
