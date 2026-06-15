#include "ModelOrchestrator.h"
#include "absl/status/status.h"
#include <filesystem>
#include <algorithm>

#include "../host/RuntimeHost.h"
#include "../events/RuntimeEventBus.h"
#include "../telemetry/RuntimeEventSources.h"

namespace cortexkernel::ai::runtime {

ModelOrchestrator::ModelOrchestrator(std::unique_ptr<BackendCapabilityRegistry> registry,
                                     std::unique_ptr<RuntimeModelPool> pool)
    : registry_(std::move(registry)), pool_(std::move(pool)) {}

absl::StatusOr<std::shared_ptr<IBackendSession>> ModelOrchestrator::createSession(
    const std::string& modelPath, const RuntimeRequest& request) {
  
  auto adapter = routeRequest(modelPath, request);
  if (!adapter) {
    return absl::NotFoundError("No capable backend found for model: " + modelPath);
  }

  RuntimeHost::instance().eventBus().publish({
      RuntimeEventType::ADAPTER_SELECTED,
      "ModelOrchestrator",
      "Routed model " + modelPath + " to backend " + adapter->backendId()
  });

  auto lease_result = pool_->acquireModel(modelPath, *adapter, request);
  if (!lease_result.ok()) {
    return lease_result.status();
  }

  auto session = adapter->createSession(lease_result.value().shared());
  if (!session) {
    return absl::InternalError("Failed to create session via adapter: " + adapter->backendId());
  }

  return session;
}

namespace {

// Scoring mechanism for backend selection.
// 0 = incapable, higher is better.
int calculateMatchScore(const IBackendAdapter& adapter, const RuntimeRequest& request) {
  const auto& caps = adapter.capabilities();
  int score = 10; // Baseline for an adapter that exists

  // 1. Vision
  bool needs_vision = false;
  for (const auto& msg : request.history) {
    for (const auto& part : msg.parts) {
      if (part.type == ai_core::ContentPartType::IMAGE) {
        needs_vision = true;
        break;
      }
    }
    if (needs_vision) break;
  }
  if (needs_vision) {
    if (!caps.supports_vision) return 0;
    score += 50;
  }

  // 2. Audio
  bool needs_audio = false;
  for (const auto& msg : request.history) {
    for (const auto& part : msg.parts) {
      if (part.type == ai_core::ContentPartType::AUDIO) {
        needs_audio = true;
        break;
      }
    }
    if (needs_audio) break;
  }
  if (needs_audio) {
    if (!caps.supports_audio) return 0;
    score += 50;
  }

  // 3. Embeddings
  auto it = request.metadata.find("task_type");
  if (it != request.metadata.end() && it->second == "embedding") {
    if (!caps.supports_embeddings) return 0;
    score += 100;
  }

  // 4. Streaming
  if (request.listener) {
    if (!caps.supports_streaming) return 0;
    score += 20;
  }

  // 5. Tools
  if (!request.settings.tools.empty() || request.settings.tool_choice.has_value()) {
    if (!caps.supports_tools) return 0;
    score += 30;
  }

  // 6. Structured Output
  if (request.settings.constrained_decoding.has_value()) {
    if (!caps.supports_structured_output) return 0;
    score += 30;
  }

  // 7. Thinking
  if (request.settings.enable_thinking) {
    if (!caps.supports_thinking) return 0;
    score += 20;
  }

  return score;
}

} // namespace

std::shared_ptr<IBackendAdapter> ModelOrchestrator::routeRequest(
    const std::string& modelPath, const RuntimeRequest& request) {
  
  std::string extension = std::filesystem::path(modelPath).extension().string();
  
  // If an extension is present, we MUST strictly route to an adapter that supports it.
  // If no extension is present, we can evaluate all adapters.
  std::vector<std::shared_ptr<IBackendAdapter>> candidates;
  if (!extension.empty()) {
    candidates = registry_->findAdaptersForExtension(extension);
  } else {
    candidates = registry_->getAllAdapters();
  }
  
  std::shared_ptr<IBackendAdapter> best_adapter = nullptr;
  int best_score = 0;

  for (const auto& adapter : candidates) {
    int score = calculateMatchScore(*adapter, request);
    if (score > best_score) {
      best_score = score;
      best_adapter = adapter;
    } else if (score > 0 && score == best_score) {
      // Deterministic tie-break: lowest backendId wins
      if (adapter->backendId() < best_adapter->backendId()) {
        best_adapter = adapter;
      }
    }
  }

  return best_adapter;
}

}  // namespace cortexkernel::ai::runtime
