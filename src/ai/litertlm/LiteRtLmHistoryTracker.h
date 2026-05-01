#pragma once

#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>

#include <cstddef>
#include <vector>

#ifdef CK_WITH_LITERTLM
#include "runtime/conversation/conversation.h"
#endif

namespace cortexkernel::litertlm {

enum class PrefixDiffKind { FIRST_CALL, EXTENSION, RECREATION };

struct PrefixDiffResult {
  PrefixDiffKind kind;
  // For EXTENSION, contains the new messages beyond the cached prefix.
  // Empty for FIRST_CALL and RECREATION.
  std::vector<com::cortexswarm::cortexkernel::core::ChatMessage> newMessages;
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

  std::size_t litert_history_size() const { return litert_history_size_; }

#ifdef CK_WITH_LITERTLM
  // Sync tracker state from LiteRT-LM's authoritative internal history.
  // Updates both fingerprints_ and litert_history_size_ from the LiteRT-LM
  // message list. Call inside AccessHistory() visitor after any SendMessage.
  void syncFromLiteRtHistory(const std::vector<::litert::lm::Message>& msgs);

  // Diff using LiteRT-LM's internal history size as the cache boundary.
  // Compares the prefix of incoming (up to litert_history_size_) against
  // stored fingerprints by converting ChatMessages via ToLiteRtLmMessage.
  // For EXTENSION, newMessages contains incoming[litert_history_size_..].
  PrefixDiffResult diffWithLiteRtConversion(
      const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& incoming) const;
#endif

 private:
  static std::size_t fingerprint(
      const com::cortexswarm::cortexkernel::core::ChatMessage& msg);

#ifdef CK_WITH_LITERTLM
  static std::size_t fingerprintLiteRtMessage(const ::litert::lm::Message& msg);
#endif

  std::vector<std::size_t> fingerprints_;
  std::size_t litert_history_size_ = 0;
};

}  // namespace cortexkernel::litertlm
