#include "SessionCoordinator.h"
#include <chrono>

namespace cortexkernel::ai::runtime {

LogicalSession::LogicalSession(SessionId id, std::string model_path)
    : id_(std::move(id)), model_path_(std::move(model_path)) {}

SessionId SessionCoordinator::createSession(const std::string& model_path) {
  std::lock_guard<std::mutex> lock(mutex_);
  SessionId id = "sess_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" + std::to_string(next_id_++);
  sessions_[id] = std::make_shared<LogicalSession>(id, model_path);
  return id;
}

std::shared_ptr<LogicalSession> SessionCoordinator::getSession(const SessionId& id) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = sessions_.find(id);
  if (it != sessions_.end()) {
    return it->second;
  }
  return nullptr;
}

void SessionCoordinator::destroySession(const SessionId& id) {
  std::lock_guard<std::mutex> lock(mutex_);
  sessions_.erase(id);
}

}  // namespace cortexkernel::ai::runtime
