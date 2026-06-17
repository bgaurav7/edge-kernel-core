#include "SessionCoordinator.h"
#include <chrono>
#include "../cancellation/CancellationScope.h"

namespace cortexkernel::ai::runtime {

LogicalSession::LogicalSession(SessionId id, std::string model_path,
                               std::shared_ptr<CancellationScope> scope,
                               SchedulerPriorityTier priority)
    : id_(std::move(id)),
      model_path_(std::move(model_path)),
      scope_(std::move(scope)),
      priority_(priority) {}

SessionId SessionCoordinator::createSession(
    const std::string& model_path,
    SchedulerPriorityTier priority,
    std::shared_ptr<CancellationScope> parent_scope) {
  std::lock_guard<std::mutex> lock(mutex_);
  SessionId id = "sess_" +
                 std::to_string(std::chrono::steady_clock::now()
                                    .time_since_epoch()
                                    .count()) +
                 "_" + std::to_string(next_id_++);

  auto scope = CancellationScope::create("session:" + id, std::move(parent_scope));
  sessions_[id] = std::make_shared<LogicalSession>(id, model_path, std::move(scope), priority);
  return id;
}

SessionId SessionCoordinator::createSession(
    const std::string& model_path,
    std::shared_ptr<CancellationScope> parent_scope) {
  return createSession(model_path, SchedulerPriorityTier::NORMAL, std::move(parent_scope));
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
    it->second->cancellation().cancel();
    sessions_.erase(it);
  }
}

std::shared_ptr<CancellationScope> SessionCoordinator::getOrCreateAgentScope(
    const std::string& tag) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = agent_scopes_.find(tag);
  if (it != agent_scopes_.end()) return it->second;
  auto scope = CancellationScope::create("agent:" + tag);
  agent_scopes_[tag] = scope;
  return scope;
}

void SessionCoordinator::cancelAgentScope(const std::string& tag) {
  std::shared_ptr<CancellationScope> scope;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = agent_scopes_.find(tag);
    if (it == agent_scopes_.end()) return;
    scope = it->second;
    agent_scopes_.erase(it);
  }
  if (scope) scope->cancel();
}

}  // namespace cortexkernel::ai::runtime
