#pragma once

#include <memory>
#include <mutex>
#include <vector>

#include "ai/runtime/governance/DeviceConstraints.h"
#include "ai/runtime/orchestration/BackendCapabilityRegistry.h"

namespace cortexkernel::ai::runtime {

class IBackendRegistrationPolicy {
 public:
  virtual ~IBackendRegistrationPolicy() = default;
  virtual void registerBackends(BackendCapabilityRegistry& registry) = 0;
};

class RuntimeEventBus;
class SessionCoordinator;
class GlobalInferenceScheduler;
class AdmissionController;
class ResourceGovernor;
class TelemetryManager;
class DiagnosticsProvider;
class ModelOrchestrator;

// Process-global root for the AI runtime platform (sessions, scheduler,
// admission, telemetry, governance).
class RuntimeHost {
 public:
  static RuntimeHost& instance();

  // Lifecycle
  void initialize();
  void shutdown();

  /**
   * Applies device-level runtime constraints (memory budget, queue depth).
   * Call before the first inference request; safe to call after initialize().
   */
  void configureDeviceConstraints(const DeviceConstraints& constraints);

  /**
   * Sets the policy used to register backends during initialization.
   */
  void setRegistrationPolicy(std::unique_ptr<IBackendRegistrationPolicy> policy);

  RuntimeEventBus& eventBus();
  SessionCoordinator& sessions();
  GlobalInferenceScheduler& scheduler();
  AdmissionController& admission();
  ResourceGovernor& governor();
  TelemetryManager& telemetry();
  DiagnosticsProvider& diagnostics();
  ModelOrchestrator& orchestrator();

  // For testing purposes only
  void resetForTest();

 private:
  RuntimeHost();
  ~RuntimeHost();

  RuntimeHost(const RuntimeHost&) = delete;
  RuntimeHost& operator=(const RuntimeHost&) = delete;

  std::mutex mutex_;
  bool initialized_ = false;
  std::unique_ptr<RuntimeEventBus> event_bus_;
  std::unique_ptr<SessionCoordinator> sessions_;
  std::unique_ptr<GlobalInferenceScheduler> scheduler_;
  std::unique_ptr<AdmissionController> admission_;
  std::unique_ptr<ResourceGovernor> governor_;
  std::unique_ptr<TelemetryManager> telemetry_;
  std::unique_ptr<DiagnosticsProvider> diagnostics_;
  std::unique_ptr<ModelOrchestrator> orchestrator_;
  std::unique_ptr<IBackendRegistrationPolicy> registration_policy_;
};

}  // namespace cortexkernel::ai::runtime
