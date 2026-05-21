#pragma once

#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ContentPart.h>

#include <vector>

#include "LiteRtLmTokenEstimator.h"

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
struct TruncationResult {
  std::vector<ai::ChatMessage> history;
  int droppedTurns = 0;
  int estimatedTokens = 0;
  bool wasTruncated = false;
};

class LiteRtLmHistoryTruncator {
 public:
  // TRUNCATE_MIDDLE: keep system messages + most recent turns that fit budget.
  // Drops oldest non-system turns first; image turns dropped preferentially
  // (they free 256 tokens each vs ~10-30 for text turns).
  static TruncationResult truncateMiddle(
      const std::vector<ai::ChatMessage>& history, int budget);

  // ROLLING_WINDOW: same algorithm as truncateMiddle, applied unconditionally.
  static TruncationResult rollingWindow(
      const std::vector<ai::ChatMessage>& history, int budget);

  // Public for use in LiteRtLmChatCompletion hint generation.
  static bool containsImage(const ai::ChatMessage& msg);
};

}  // namespace cortexkernel::litertlm
