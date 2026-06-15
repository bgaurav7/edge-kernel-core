#pragma once

#include <memory>
#include <string>
#include <vector>
#include "absl/status/statusor.h"
#include "BackendCapabilityRegistry.h"
#include "RuntimeModelPool.h"

namespace cortexkernel::ai::runtime {

/**
 * ModelOrchestrator: Canonical runtime model coordination system.
 * Implements routing policies and manages the residency of model resources.
 */
class ModelOrchestrator {
 public:
  ModelOrchestrator(std::unique_ptr<BackendCapabilityRegistry> registry,
                    std::unique_ptr<RuntimeModelPool> pool);
  ~ModelOrchestrator() = default;

  // Primary entry point for connectors to get a session.
  // Routes to the best backend based on capabilities and extension.
  absl::StatusOr<std::shared_ptr<IBackendSession>> createSession(
      const std::string& modelPath, const RuntimeRequest& request);

  BackendCapabilityRegistry& registry() { return *registry_; }
  RuntimeModelPool& pool() { return *pool_; }

 private:
  // Simple extension-based routing policy.
  std::shared_ptr<IBackendAdapter> routeRequest(
      const std::string& modelPath, const RuntimeRequest& request);

  std::unique_ptr<BackendCapabilityRegistry> registry_;
  std::unique_ptr<RuntimeModelPool> pool_;
};

}  // namespace cortexkernel::ai::runtime
