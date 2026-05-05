#include "LiteRtLmHistoryTruncator.h"

#include <com/cortexswarm/cortexkernel/core/ContentPart.h>

namespace cortexkernel::litertlm {

namespace core = com::cortexswarm::cortexkernel::core;

TruncationResult LiteRtLmHistoryTruncator::truncateMiddle(
    const std::vector<core::ChatMessage>& history, int budget) {
  int current = LiteRtLmTokenEstimator::estimatePrefill(history);
  if (current <= budget) {
    return TruncationResult{history, 0, current, false};
  }

  std::vector<core::ChatMessage> system_msgs;
  std::vector<core::ChatMessage> turns;
  for (const auto& msg : history) {
    if (isSystemMessage(msg)) {
      system_msgs.push_back(msg);
    } else {
      turns.push_back(msg);
    }
  }

  int system_cost = LiteRtLmTokenEstimator::estimatePrefill(system_msgs);
  int available = budget - system_cost;

  if (available <= 0) {
    // System messages alone exceed budget — keep last turn as minimum.
    std::vector<core::ChatMessage> minimal = system_msgs;
    if (!turns.empty()) minimal.push_back(turns.back());
    return TruncationResult{
        minimal,
        static_cast<int>(turns.size()) - 1,
        LiteRtLmTokenEstimator::estimatePrefill(minimal),
        true};
  }

  std::vector<core::ChatMessage> candidates = turns;
  int dropped = 0;

  // Phase 1: drop oldest image-containing turns first — high-value drops (256+ tokens).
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

  std::vector<core::ChatMessage> result = system_msgs;
  result.insert(result.end(), candidates.begin(), candidates.end());

  return TruncationResult{
      result,
      dropped,
      LiteRtLmTokenEstimator::estimatePrefill(result),
      dropped > 0};
}

TruncationResult LiteRtLmHistoryTruncator::rollingWindow(
    const std::vector<core::ChatMessage>& history, int budget) {
  return truncateMiddle(history, budget);
}

bool LiteRtLmHistoryTruncator::isSystemMessage(const core::ChatMessage& msg) {
  return msg.role == core::ChatRole::SYSTEM;
}

bool LiteRtLmHistoryTruncator::containsImage(const core::ChatMessage& msg) {
  for (const auto& part : msg.parts) {
    if (part.type == core::ContentPartType::IMAGE) return true;
  }
  return false;
}

}  // namespace cortexkernel::litertlm
