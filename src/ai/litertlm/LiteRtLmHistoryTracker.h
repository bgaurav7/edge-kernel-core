#pragma once

#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>

#include <cstddef>
#include <vector>

namespace cortexkernel::litertlm {

enum class PrefixDiffKind { FIRST_CALL, EXTENSION, RECREATION };

struct PrefixDiffResult {
  PrefixDiffKind kind;
  // EXTENSION only: the single new message appended beyond the cached prefix.
  std::vector<com::cortexswarm::cortexkernel::core::ChatMessage> newMessages;
  // FIRST_CALL / RECREATION: history[0..n-2] to replay via Preface.
  std::vector<com::cortexswarm::cortexkernel::core::ChatMessage> replayHistory;
};

// Tracks fingerprints of the conversation history loaded in a Conversation's
// KV-cache. On each call, diff() classifies the incoming history so the caller
// can decide whether to extend or recreate the Conversation.
class LiteRtLmHistoryTracker {
 public:
  LiteRtLmHistoryTracker() = default;

  // Classify incoming history relative to the cached fingerprints.
  //   FIRST_CALL  — no cached history yet.
  //   EXTENSION   — incoming has exactly one new message beyond the cached
  //                 prefix and that prefix matches fingerprint-by-fingerprint.
  //   RECREATION  — prefix diverges or incoming is shorter / same length.
  PrefixDiffResult diff(
      const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& incoming) const;

  // Store fingerprints for history. Call after a successful SendMessage so the
  // next diff() knows what is in the KV-cache.
  void update(
      const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history);

  void reset();

  std::size_t cached_size() const { return fingerprints_.size(); }

 private:
  static std::size_t fingerprint(
      const com::cortexswarm::cortexkernel::core::ChatMessage& msg);

  std::vector<std::size_t> fingerprints_;
};

}  // namespace cortexkernel::litertlm
