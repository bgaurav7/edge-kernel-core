#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "ai/runtime/interfaces/BackendInterfaces.h"

namespace cortexkernel::ai::runtime {

/**
 * BackendCapabilities: Declares what a backend adapter can handle.
 *
 * Used by ModelOrchestrator for capability-aware routing: only adapters that
 * satisfy all required capabilities for a request will be considered.
 */
struct BackendCapabilities {
  std::string backendId;

  bool supportsStreaming         = true;
  bool supportsVision            = false;
  bool supportsAudio             = false;
  bool supportsEmbeddings        = false;
  bool supportsStructuredOutput  = false;
  bool supportsTools             = false;
  bool supportsThinking          = false;

  // Supported model file extensions (e.g. ".tflite", ".gguf").
  // Empty = no format restriction (accepts all).
  std::vector<std::string> supportedModelExtensions;
};

/**
 * RoutingRequest: Capability requirements for selecting a backend adapter.
 */
struct RoutingRequest {
  std::string modelPath;
  bool requiresVision           = false;
  bool requiresAudio            = false;
  bool requiresEmbeddings       = false;
  bool requiresStreaming         = false;
  bool requiresStructuredOutput = false;
  bool requiresTools             = false;
  bool requiresThinking          = false;
};

/**
 * ModelOrchestrator: Capability-aware backend selection and lifecycle.
 *
 * Multiple backends register with their BackendCapabilities; the orchestrator
 * selects the best match via calculateMatchScore() on each inference request.
 *
 * Design:
 *  - First registered adapter matching all required capabilities wins ties by
 *    registration order (deterministic, no random tie-breaking).
 *  - A required capability that no adapter satisfies returns nullptr (fail-fast).
 *  - RuntimeHost::setBackend() auto-registers with conservative defaults for
 *    single-backend backward compatibility.
 */
class ModelOrchestrator {
 public:
  ModelOrchestrator() = default;
  ~ModelOrchestrator() = default;

  ModelOrchestrator(const ModelOrchestrator&) = delete;
  ModelOrchestrator& operator=(const ModelOrchestrator&) = delete;

  // Register a backend with the given capabilities.
  // Thread-safe; re-registers if the backendId already exists.
  void registerAdapter(std::shared_ptr<IBackendAdapter> adapter,
                       BackendCapabilities caps);

  // Remove a previously registered backend.
  void unregisterAdapter(const std::string& backendId);

  // Select the best adapter for a routing request.
  // Returns nullptr if no capable adapter is registered.
  std::shared_ptr<IBackendAdapter> selectAdapter(const RoutingRequest& req) const;

  // Returns the first registered adapter (backward-compat single-backend path).
  std::shared_ptr<IBackendAdapter> primaryAdapter() const;

  size_t adapterCount() const;
  bool hasAdapters() const;

 private:
  // Higher score = better match. Negative = disqualified (missing required cap).
  int calculateMatchScore(const BackendCapabilities& caps,
                          const RoutingRequest& req) const;

  mutable std::mutex mutex_;

  struct AdapterEntry {
    std::shared_ptr<IBackendAdapter> adapter;
    BackendCapabilities capabilities;
  };
  std::vector<AdapterEntry> adapters_;
};

}  // namespace cortexkernel::ai::runtime
