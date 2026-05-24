#pragma once

#include <string>
#include <memory>
#include <mutex>
#include <unordered_map>
#include "ai/runtime/interfaces/BackendInterfaces.h"

namespace cortexkernel::ai::runtime {

// Opaque logical session identifier owned by SessionCoordinator (Phase 2+).
using SessionId = std::string;

inline bool isValidSessionId(const SessionId& id) { return !id.empty(); }

// Represents a runtime-owned execution session.
// Decouples connector identity from backend Engine identity.
class LogicalSession {
 public:
  explicit LogicalSession(SessionId id, std::string model_path);
  ~LogicalSession() = default;

  SessionId id() const { return id_; }
  std::string modelPath() const { return model_path_; }

  // Phase 2: Attaches backend execution state (LiteRT Conversation, etc)
  void attachBackendSession(std::shared_ptr<IBackendSession> backend_session) {
    std::lock_guard<std::mutex> lock(mutex_);
    backend_session_ = backend_session;
  }

  std::shared_ptr<IBackendSession> getBackendSession() {
    std::lock_guard<std::mutex> lock(mutex_);
    return backend_session_;
  }

 private:
  SessionId id_;
  std::string model_path_;
  std::mutex mutex_;
  std::shared_ptr<IBackendSession> backend_session_;
};

class SessionCoordinator {
 public:
  SessionCoordinator() = default;

  SessionId createSession(const std::string& model_path);
  std::shared_ptr<LogicalSession> getSession(const SessionId& id);
  void destroySession(const SessionId& id);

  // Phase 2 Test API
  size_t activeSessionCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return sessions_.size();
  }

 private:
  mutable std::mutex mutex_;
  std::unordered_map<SessionId, std::shared_ptr<LogicalSession>> sessions_;
  uint64_t next_id_ = 1;
};

}  // namespace cortexkernel::ai::runtime
