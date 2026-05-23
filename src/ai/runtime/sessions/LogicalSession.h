#pragma once

#include "SessionId.h"

namespace cortexkernel::core::ai::runtime {

// Backend-agnostic session record. Execution state (KV, Conversation) stays on
// the backend adapter until SessionCoordinator fully owns lifecycle (Phase 2).
struct LogicalSession {
  SessionId id;
};

}  // namespace cortexkernel::core::ai::runtime
