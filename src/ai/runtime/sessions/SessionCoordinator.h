#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include "ai/runtime/interfaces/BackendInterfaces.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"

namespace litekernel::ai::runtime {

using SessionId = std::string;

inline bool isValidSessionId(const SessionId& id) { return !id.empty(); }

class CancellationScope;

// Represents a runtime-owned execution session.
// Decouples connector identity from backend engine identity.
// Backend-agnostic: works across LiteRT, llama.cpp, ONNX, and future backends.
class LogicalSession {
 public:
  explicit LogicalSession(SessionId id, std::string model_path,
                          std::shared_ptr<CancellationScope> parent,
                          SchedulerPriorityTier priority = SchedulerPriorityTier::NORMAL);
  ~LogicalSession() = default;

  SessionId id() const { return id_; }
  std::string modelPath() const { return model_path_; }
  // The scope for requests submitted from now on.
  std::shared_ptr<CancellationScope> cancellation() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return scope_;
  }

  std::shared_ptr<CancellationScope> parentScope() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return parent_;
  }

  // Moves later requests to a new scope under `parent` and returns the old one
  // for the caller to cancel. A cancelled scope is never reused.
  std::shared_ptr<CancellationScope> renewScope(
      std::shared_ptr<CancellationScope> parent);
  SchedulerPriorityTier executionPriority() const { return priority_; }

  void attachBackendSession(std::shared_ptr<IBackendSession> backend_session) {
    std::lock_guard<std::mutex> lock(mutex_);
    backend_session_ = backend_session;
  }

  std::shared_ptr<IBackendSession> getBackendSession() {
    std::lock_guard<std::mutex> lock(mutex_);
    return backend_session_;
  }

  template <typename T>
  std::shared_ptr<T> backendAs() {
    return std::static_pointer_cast<T>(getBackendSession());
  }

 private:
  SessionId id_;
  std::string model_path_;
  std::shared_ptr<CancellationScope> parent_;
  std::shared_ptr<CancellationScope> scope_;
  SchedulerPriorityTier priority_;
  mutable std::mutex mutex_;
  std::shared_ptr<IBackendSession> backend_session_;
};

class SessionCoordinator {
 public:
  SessionCoordinator() = default;

  // Creates a session with optional scheduler priority and parent cancellation scope.
  SessionId createSession(const std::string& model_path,
                          SchedulerPriorityTier priority = SchedulerPriorityTier::NORMAL,
                          std::shared_ptr<CancellationScope> parent_scope = nullptr);

  // Backward-compatible overload (creates with NORMAL priority).
  SessionId createSession(const std::string& model_path,
                          std::shared_ptr<CancellationScope> parent_scope);

  std::shared_ptr<LogicalSession> getSession(const SessionId& id);
  void destroySession(const SessionId& id);
  // Cancels the session's requests. The session stays open.
  void cancelSession(const SessionId& id);

  size_t activeSessionCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return sessions_.size();
  }

  // Agent-scope management: named scopes for multi-session cancellation groups.

  // Returns or creates the named agent scope. Thread-safe.
  std::shared_ptr<CancellationScope> getOrCreateAgentScope(const std::string& tag);

  // Cancels the requests of all sessions sharing the tag. They stay open.
  void cancelAgentScope(const std::string& tag);

  // Background session ref-counting; used to clear governor suppression
  // when the last background session closes.
  void incrementBackgroundCount() {
    background_count_.fetch_add(1, std::memory_order_relaxed);
  }
  int decrementBackgroundCount() {
    return static_cast<int>(
        background_count_.fetch_sub(1, std::memory_order_acq_rel) - 1);
  }

 private:
  mutable std::mutex mutex_;
  std::unordered_map<SessionId, std::shared_ptr<LogicalSession>> sessions_;
  std::unordered_map<std::string, std::shared_ptr<CancellationScope>> agent_scopes_;
  uint64_t next_id_ = 1;
  std::atomic<int> background_count_{0};
};

}  // namespace litekernel::ai::runtime
