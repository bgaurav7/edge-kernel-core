#pragma once

#include <string>
#include <memory>
#include "../host/RuntimeHost.h"
#include "../sessions/SessionCoordinator.h"

namespace cortexkernel::ai::runtime {

/**
 * RAII wrapper for connector-to-runtime session association.
 * Standardizes initialize() + createSession() + destroySession().
 */
class ConnectorRuntimeSession {
 public:
  explicit ConnectorRuntimeSession(const std::string& model_id) {
    RuntimeHost::instance().initialize();
    session_id_ = RuntimeHost::instance().sessions().createSession(model_id);
  }

  ~ConnectorRuntimeSession() {
    if (!session_id_.empty()) {
      RuntimeHost::instance().sessions().destroySession(session_id_);
    }
  }

  // Non-copyable
  ConnectorRuntimeSession(const ConnectorRuntimeSession&) = delete;
  ConnectorRuntimeSession& operator=(const ConnectorRuntimeSession&) = delete;

  const std::string& id() const { return session_id_; }

  std::shared_ptr<LogicalSession> logical() const {
    return RuntimeHost::instance().sessions().getSession(session_id_);
  }

 private:
  std::string session_id_;
};

}  // namespace cortexkernel::ai::runtime
