#pragma once

#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ExecutionSettings.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace cortexkernel::core::ai::runtime {

namespace ai_core = ::cortexkernel::core::ai;

// Encapsulates a runtime inference request independent of public API or backend.
struct RuntimeRequest {
  // Phase 2: SessionCoordinator will own and populate the sessionId.
  std::string sessionId;
  std::vector<ai_core::ChatMessage> history;
  ai_core::ExecutionSettings settings;
  // Tracing, QoS, metadata, etc.
  std::unordered_map<std::string, std::string> metadata;
};

// Encapsulates a runtime inference response.
struct RuntimeResponse {
  std::string sessionId;
  ai_core::InferenceResult result;
};

}  // namespace cortexkernel::core::ai::runtime
