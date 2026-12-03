#include "SessionCoordinator.h"
#include <chrono>
#include <vector>
#include "../cancellation/CancellationScope.h"

namespace edgekernel::ai::runtime {

LogicalSession::LogicalSession(SessionId id, std::string model_path,
                               std::shared_ptr<CancellationScope> parent,
                               SchedulerPriorityTier priority)
    : id_(std::move(id)),
      model_path_(std::move(model_path)),
      parent_(std::move(parent)),
      scope_(CancellationScope::create("session:" + id_, parent_)),
      priority_(priority) {}

std::shared_ptr<CancellationScope> LogicalSession::renewScope(
    std::shared_ptr<CancellationScope> parent) {
  auto fresh = CancellationScope::create("session:" + id_, parent);
  std::lock_guard<std::mutex> lock(mutex_);
  parent_ = std::move(parent);
  scope_.swap(fresh);
  return fresh;
}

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

  sessions_[id] = std::make_shared<LogicalSession>(
      id, model_path, std::move(parent_scope), priority);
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

// Cancel handlers reach listener code, so no method cancels under mutex_.

void SessionCoordinator::destroySession(const SessionId& id) {
  std::shared_ptr<LogicalSession> session;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = sessions_.find(id);
    if (it == sessions_.end()) return;
    session = std::move(it->second);
    sessions_.erase(it);
  }
  session->cancellation()->cancel();
}

void SessionCoordinator::cancelSession(const SessionId& id) {
  std::shared_ptr<CancellationScope> old;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = sessions_.find(id);
    if (it == sessions_.end()) return;
    old = it->second->renewScope(it->second->parentScope());
  }
  old->cancel();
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
  // Session scopes stay alive here until the cancel below has reached them.
  std::vector<std::shared_ptr<CancellationScope>> old;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = agent_scopes_.find(tag);
    if (it == agent_scopes_.end()) return;
    scope = it->second;
    auto fresh = CancellationScope::create("agent:" + tag);
    for (auto& [id, session] : sessions_) {
      if (session->parentScope() == scope) {
        old.push_back(session->renewScope(fresh));
      }
    }
    if (old.empty()) {
      agent_scopes_.erase(it);
    } else {
      it->second = fresh;
    }
  }
  scope->cancel();
}

}  // namespace edgekernel::ai::runtime
