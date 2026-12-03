#pragma once

#include <memory>
#include <mutex>

#include "ai/runtime/governance/DeviceConstraints.h"
#include "ai/runtime/governance/GpuHealthState.h"
#include "ai/runtime/interfaces/BackendInterfaces.h"
#include "ai/runtime/orchestration/IBackendRegistrationPolicy.h"
#include "ai/runtime/orchestration/ModelOrchestrator.h"

namespace edgekernel::ai::runtime {

class SessionCoordinator;
class GlobalInferenceScheduler;
class ResourceGovernor;
class TelemetryManager;
class DiagnosticsProvider;

/**
 * RuntimeHost: Process-global root for the AI runtime platform.
 *
 * Owns sessions, scheduler, governance, telemetry, orchestration, and GPU
 * health. All subsystems are composed here and accessed via typed accessors.
 *
 * Preferred usage — pluggable policy (set before initialize()):
 *   RuntimeHost::instance().setRegistrationPolicy(std::make_unique<MyPolicy>());
 *   RuntimeHost::instance().initialize();
 *
 * Single-backend convenience (auto-registers with default capabilities):
 *   RuntimeHost::instance().setBackend(std::make_unique<MyAdapter>());
 */
class RuntimeHost {
 public:
  static RuntimeHost& instance();

  void initialize();
  void shutdown();

  // Sets device-level resource constraints (memory budget, queue depth).
  void configureDeviceConstraints(const DeviceConstraints& constraints);

  // Single-backend convenience: registers the adapter with the orchestrator
  // using default capabilities. Backward-compatible with existing factory code.
  void setBackend(std::unique_ptr<IBackendAdapter> backend);

  // Pluggable backend registration policy (called once during initialize()).
  // Must be set before initialize() for it to take effect.
  void setRegistrationPolicy(
      std::unique_ptr<IBackendRegistrationPolicy> policy);

  bool hasBackend() const;

  bool isInitialized() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return initialized_;
  }

  SessionCoordinator& sessions();
  GlobalInferenceScheduler& scheduler();
  ResourceGovernor& governor();
  TelemetryManager& telemetry();
  DiagnosticsProvider& diagnostics();
  ModelOrchestrator& orchestrator();
  GpuHealthState& gpuHealth();

  // Returns the primary (or only) backend adapter via the orchestrator.
  // Terminates if no backend is registered.
  IBackendAdapter& backend();

  void resetForTest();

 private:
  RuntimeHost();
  ~RuntimeHost();

  RuntimeHost(const RuntimeHost&) = delete;
  RuntimeHost& operator=(const RuntimeHost&) = delete;

  mutable std::mutex mutex_;
  bool initialized_ = false;

  std::unique_ptr<SessionCoordinator> sessions_;
  std::unique_ptr<GlobalInferenceScheduler> scheduler_;
  std::unique_ptr<ResourceGovernor> governor_;
  std::unique_ptr<TelemetryManager> telemetry_;
  std::unique_ptr<DiagnosticsProvider> diagnostics_;
  std::unique_ptr<ModelOrchestrator> orchestrator_;
  std::unique_ptr<GpuHealthState> gpu_health_;
  std::unique_ptr<IBackendRegistrationPolicy> registration_policy_;
};

}  // namespace edgekernel::ai::runtime
