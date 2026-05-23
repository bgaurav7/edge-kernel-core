#pragma once

#include <string>

namespace cortexkernel::core::ai::runtime {

// Opaque logical session identifier owned by SessionCoordinator (Phase 2+).
using SessionId = std::string;

inline bool isValidSessionId(const SessionId& id) { return !id.empty(); }

}  // namespace cortexkernel::core::ai::runtime
