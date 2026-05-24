#pragma once

#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ExecutionSettings.h>
#include <cortexkernel/core/ai/InferenceResult.h>
#include <cortexkernel/core/ai/StreamingCallback.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace cortexkernel::ai::runtime {

namespace ai_core = ::cortexkernel::core::ai;

// Encapsulates a runtime inference request independent of public API or backend.
struct RuntimeRequest {
  // Phase 2: SessionCoordinator will own and populate the sessionId.
  std::string sessionId;
  std::vector<ai_core::ChatMessage> history;
  ai_core::ExecutionSettings settings;
  // Optional listener for streaming responses.
  std::shared_ptr<ai_core::StreamingCallback> listener;
  // Tracing, QoS, metadata, etc.
  std::unordered_map<std::string, std::string> metadata;
};

// Encapsulates a runtime inference response.
struct RuntimeResponse {
  std::string sessionId;
  ai_core::InferenceResult result;
};

}  // namespace cortexkernel::ai::runtime
