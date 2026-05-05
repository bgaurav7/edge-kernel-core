#pragma once

#include "LiteRtLmTokenEstimator.h"

#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>

#include <vector>

namespace cortexkernel::litertlm {

struct TruncationResult {
  std::vector<com::cortexswarm::cortexkernel::core::ChatMessage> history;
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
      const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
      int budget);

  // ROLLING_WINDOW: same algorithm as truncateMiddle, applied unconditionally.
  static TruncationResult rollingWindow(
      const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
      int budget);

  // Public for use in LiteRtLmChatCompletion hint generation.
  static bool containsImage(const com::cortexswarm::cortexkernel::core::ChatMessage& msg);

 private:
  static bool isSystemMessage(const com::cortexswarm::cortexkernel::core::ChatMessage& msg);
};

}  // namespace cortexkernel::litertlm
