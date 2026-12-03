#pragma once

#include <edgekernel/core/ai/ChatMessage.h>

#include <cstddef>
#include <string>
#include <vector>

namespace edgekernel::ai::runtime {

namespace ai = ::edgekernel::core::ai;
enum class PrefixDiffKind { FIRST_CALL, EXTENSION, RECREATION };

struct PrefixDiffResult {
  PrefixDiffKind kind;
  // For EXTENSION, contains the new messages beyond the cached prefix.
  // Empty for FIRST_CALL and RECREATION.
  std::vector<ai::ChatMessage> newMessages;
};

// Tracks fingerprints of the conversation history loaded in a Conversation's
// KV-cache. On each call, diff() classifies the incoming history so the caller
// can decide whether to extend or recreate the Conversation.
// Owner: core::ai::runtime
// This is a generic session-state tracking concept that should NOT depend on
// backend internals.
class HistoryPrefixTracker {
 public:
  HistoryPrefixTracker() = default;

  // Classify incoming history relative to the cached fingerprints.
  //   FIRST_CALL  — no cached history yet.
  //   EXTENSION   — incoming has exactly one new message beyond the cached
  //                 prefix and that prefix matches fingerprint-by-fingerprint.
  //   RECREATION  — prefix diverges or incoming is shorter / same length.
  PrefixDiffResult diff(const std::vector<ai::ChatMessage>& incoming) const;

  // Store fingerprints for history. Call after a successful SendMessage so the
  // next diff() knows what is in the KV-cache.
  void update(const std::vector<ai::ChatMessage>& history);

  void reset();

  std::size_t cached_size() const { return fingerprints_.size(); }

  std::size_t backend_history_boundary() const {
    return backend_history_boundary_;
  }

  // Sync tracker state from the backend's authoritative internal history.
  // Accepts serialized (JSON-dumped) message strings; backend-agnostic.
  void syncFromSerializedHistory(
      const std::vector<std::string>& serializedMsgs);

  // Diff using the backend's internal history size as the cache boundary.
  // serializedIncoming must be the same messages as incoming, serialized to
  // strings in the same format used by syncFromSerializedHistory.
  PrefixDiffResult diffWithSerializedHistory(
      const std::vector<ai::ChatMessage>& incoming,
      const std::vector<std::string>& serializedIncoming) const;

 private:
  static std::size_t fingerprint(const ai::ChatMessage& msg);
  static std::size_t fingerprintDumpedMessage(const std::string& dumpedMsg);

  std::vector<std::size_t> fingerprints_;
  std::size_t backend_history_boundary_ = 0;
};

}  // namespace edgekernel::ai::runtime
