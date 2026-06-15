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

/**
 * InferenceQoS: Controls scheduler priority tier for a request.
 * Values are ordered lowest-value = highest priority so a simple integer
 * comparison is sufficient for bucket indexing.
 */
enum class InferenceQoS {
  INTERACTIVE = 0,  // User-facing; minimize latency above all else
  NORMAL      = 1,  // Default; balanced latency/throughput
  BACKGROUND  = 2,  // Non-urgent; yields to higher-priority requests
  BATCH       = 3   // Bulk processing; lowest priority
};

// Encapsulates a runtime inference request independent of public API or backend.
struct RuntimeRequest {
  std::string sessionId;
  std::vector<ai_core::ChatMessage> history;
  ai_core::ExecutionSettings settings;
  // Optional listener for streaming responses.
  std::shared_ptr<ai_core::StreamingCallback> listener;

  // Scheduler priority for this request.
  InferenceQoS qos = InferenceQoS::NORMAL;

  // Backend-specific config json (e.g. serialized EngineConfig for LiteRT).
  std::string backend_config_json;

  // Arbitrary tracing and routing metadata.
  std::unordered_map<std::string, std::string> metadata;
};

// Encapsulates a runtime inference response.
struct RuntimeResponse {
  std::string sessionId;
  ai_core::InferenceResult result;
};

}  // namespace cortexkernel::ai::runtime
