#include "SessionCoordinator.h"

#include <string>

namespace cortexkernel::core::ai::runtime {

SessionId SessionCoordinator::createSession() {
  std::lock_guard<std::mutex> lock(mutex_);
  const SessionId id = "ck-session-" + std::to_string(next_id_++);
  sessions_.emplace(id, LogicalSession{id});
  return id;
}

std::optional<LogicalSession> SessionCoordinator::findSession(
    const SessionId& id) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto it = sessions_.find(id);
  if (it == sessions_.end()) {
    return std::nullopt;
  }
  return it->second;
}

bool SessionCoordinator::destroySession(const SessionId& id) {
  std::lock_guard<std::mutex> lock(mutex_);
  return sessions_.erase(id) > 0;
}

std::size_t SessionCoordinator::activeSessionCount() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return sessions_.size();
}

}  // namespace cortexkernel::core::ai::runtime
