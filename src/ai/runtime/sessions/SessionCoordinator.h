#pragma once

#include "LogicalSession.h"
#include "SessionId.h"

#include <cstdint>
#include <mutex>
#include <optional>
#include <unordered_map>

namespace cortexkernel::core::ai::runtime {

// Owns logical session identity and lookup. Phase 2: cancellation trees,
// persistence metadata, and detaching LiteRtLmChatSession from connectors.
class SessionCoordinator {
 public:
  SessionCoordinator() = default;

  SessionId createSession();
  std::optional<LogicalSession> findSession(const SessionId& id) const;
  bool destroySession(const SessionId& id);
  std::size_t activeSessionCount() const;

 private:
  mutable std::mutex mutex_;
  std::uint64_t next_id_ = 1;
  std::unordered_map<SessionId, LogicalSession> sessions_;
};

}  // namespace cortexkernel::core::ai::runtime
