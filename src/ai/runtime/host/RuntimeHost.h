#pragma once

#include <memory>
#include <mutex>

namespace cortexkernel::ai::runtime {

class RuntimeEventBus;
class SessionCoordinator;
class GlobalInferenceScheduler;
class AdmissionController;
class ResourceGovernor;
class TelemetryManager;
class DiagnosticsProvider;

// Process-global root for the AI runtime platform (sessions, scheduler,
// admission, telemetry, governance).
class RuntimeHost {
 public:
  static RuntimeHost& instance();

  // Lifecycle
  void initialize();
  void shutdown();

  RuntimeEventBus& eventBus();
  SessionCoordinator& sessions();
  GlobalInferenceScheduler& scheduler();
  AdmissionController& admission();
  ResourceGovernor& governor();
  TelemetryManager& telemetry();
  DiagnosticsProvider& diagnostics();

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
};

}  // namespace cortexkernel::ai::runtime
