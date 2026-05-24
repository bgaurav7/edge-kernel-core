#include "SessionCoordinator.h"
#include <chrono>
#include "../cancellation/CancellationScope.h"

namespace cortexkernel::ai::runtime {

LogicalSession::LogicalSession(SessionId id, std::string model_path,
                               std::shared_ptr<CancellationScope> scope)
    : id_(std::move(id)),
      model_path_(std::move(model_path)),
      scope_(std::move(scope)) {}

SessionId SessionCoordinator::createSession(const std::string& model_path,
                                        std::shared_ptr<CancellationScope> parent_scope) {
  std::lock_guard<std::mutex> lock(mutex_);
  SessionId id = "sess_" +
                 std::to_string(std::chrono::steady_clock::now()
                                    .time_since_epoch()
                                    .count()) +
                 "_" + std::to_string(next_id_++);
                 
  // Create a root cancellation scope for the session.
  // Linked to an Agent or Workflow scope if provided.
  auto scope = CancellationScope::create("session:" + id, std::move(parent_scope));
  
  sessions_[id] = std::make_shared<LogicalSession>(id, model_path, std::move(scope));
  return id;
}

std::shared_ptr<LogicalSession> SessionCoordinator::getSession(
    const SessionId& id) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = sessions_.find(id);
  if (it != sessions_.end()) {
    return it->second;
  }
  return nullptr;
}

void SessionCoordinator::destroySession(const SessionId& id) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = sessions_.find(id);
  if (it != sessions_.end()) {
    // Phase 3: Explicitly cancel the scope before destroying to ensure 
    // any orphaned in-flight jobs are aware.
    it->second->cancellation().cancel();
    sessions_.erase(it);
  }
}

}  // namespace cortexkernel::ai::runtime
