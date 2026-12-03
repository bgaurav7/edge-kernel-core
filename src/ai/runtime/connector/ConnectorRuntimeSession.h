#pragma once

#include <memory>
#include <string>

#include "../cancellation/CancellationScope.h"
#include "../host/RuntimeHost.h"
#include "../sessions/SessionCoordinator.h"

namespace edgekernel::ai::runtime {

/**
 * RAII wrapper for connector-to-runtime session association.
 *
 * Accepts an optional parent CancellationScope to participate in the
 * hierarchical cancellation tree.  Pass an agent-level scope here to
 * allow cancelling all sessions belonging to an agent in one call:
 *
 *   auto agent_scope = CancellationScope::create("my-agent");
 *   ConnectorRuntimeSession sess_a(model, agent_scope);
 *   ConnectorRuntimeSession sess_b(model, agent_scope);
 *   agent_scope->cancel();  // cancels both sessions and their in-flight jobs
 */
class ConnectorRuntimeSession {
 public:
  // Accepts an external session ID from InferenceRuntime::createSession().
  // Lifecycle is managed by the caller (owns_session=false means no destroy on
  // dtor).
  explicit ConnectorRuntimeSession(SessionId session_id, bool owns_session)
      : session_id_(std::move(session_id)), owns_session_(owns_session) {}

  ~ConnectorRuntimeSession() {
    if (!session_id_.empty() && owns_session_) {
      RuntimeHost::instance().sessions().destroySession(session_id_);
    }
  }

  ConnectorRuntimeSession(const ConnectorRuntimeSession&) = delete;
  ConnectorRuntimeSession& operator=(const ConnectorRuntimeSession&) = delete;

  const std::string& id() const { return session_id_; }

  std::shared_ptr<LogicalSession> logical() const {
    return RuntimeHost::instance().sessions().getSession(session_id_);
  }

 private:
  std::string session_id_;
  bool owns_session_ = false;
};

}  // namespace edgekernel::ai::runtime
