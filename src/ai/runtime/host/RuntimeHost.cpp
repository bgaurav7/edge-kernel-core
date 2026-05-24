#include "RuntimeHost.h"

#include "../events/RuntimeEventBus.h"
#include "../governance/AdmissionController.h"
#include "../governance/MemoryBudgetManager.h"
#include "../governance/ResourceGovernor.h"
#include "../governance/ThermalGovernor.h"
#include "../scheduler/GlobalInferenceScheduler.h"
#include "../sessions/SessionCoordinator.h"
#include "../governance/ThermalPlatformMonitor.h"
#include "../telemetry/DiagnosticsProvider.h"
#include "../telemetry/TelemetryManager.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace cortexkernel::ai::runtime {

namespace {

#if defined(__ANDROID__) || \
    (defined(__APPLE__) && (TARGET_OS_IOS || TARGET_OS_TV || TARGET_OS_WATCH))
constexpr bool kEnablePlatformThermalMonitor = true;
#else
constexpr bool kEnablePlatformThermalMonitor = false;
#endif

}  // namespace

RuntimeHost& RuntimeHost::instance() {
  static RuntimeHost host;
  return host;
}

RuntimeHost::RuntimeHost()
    : event_bus_(std::make_unique<RuntimeEventBus>()),
      sessions_(std::make_unique<SessionCoordinator>()),
      scheduler_(std::make_unique<GlobalInferenceScheduler>()),
      telemetry_(std::make_unique<TelemetryManager>()),
      diagnostics_(std::make_unique<DiagnosticsProvider>()) {
  
  // Inject dependencies (Phase 3 Decoupling)
  auto thermal = std::make_unique<ThermalGovernor>(telemetry_.get());
  auto memory = std::make_unique<MemoryBudgetManager>();
  
  governor_ = std::make_unique<ResourceGovernor>(
      std::move(memory), std::move(thermal));
      
  admission_ = std::make_unique<AdmissionController>(
      governor_.get(), &governor_->thermal());

  governor_->set_admission_controller(admission_.get());
}

RuntimeHost::~RuntimeHost() { shutdown(); }

void RuntimeHost::initialize() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (initialized_) return;
  if constexpr (kEnablePlatformThermalMonitor) {
    thermal_platform_monitor_ensure_started();
  }
  initialized_ = true;
}

void RuntimeHost::shutdown() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!initialized_) return;
  if constexpr (kEnablePlatformThermalMonitor) {
    thermal_platform_monitor_stop();
  }
  if (scheduler_) {
    scheduler_->shutdown();
  }
  initialized_ = false;
}

RuntimeEventBus& RuntimeHost::eventBus() { return *event_bus_; }

SessionCoordinator& RuntimeHost::sessions() { return *sessions_; }

GlobalInferenceScheduler& RuntimeHost::scheduler() { return *scheduler_; }

AdmissionController& RuntimeHost::admission() { return *admission_; }

ResourceGovernor& RuntimeHost::governor() { return *governor_; }

TelemetryManager& RuntimeHost::telemetry() { return *telemetry_; }

DiagnosticsProvider& RuntimeHost::diagnostics() { return *diagnostics_; }

void RuntimeHost::resetForTest() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (scheduler_) {
    scheduler_->shutdown();
  }
  event_bus_ = std::make_unique<RuntimeEventBus>();
  sessions_ = std::make_unique<SessionCoordinator>();
  scheduler_ = std::make_unique<GlobalInferenceScheduler>();
  telemetry_ = std::make_unique<TelemetryManager>();
  diagnostics_ = std::make_unique<DiagnosticsProvider>();
  
  auto thermal = std::make_unique<ThermalGovernor>(telemetry_.get());
  auto memory = std::make_unique<MemoryBudgetManager>();
  governor_ = std::make_unique<ResourceGovernor>(std::move(memory), std::move(thermal));
  admission_ = std::make_unique<AdmissionController>(governor_.get(), &governor_->thermal());
  governor_->set_admission_controller(admission_.get());
  
  initialized_ = true;
}

}  // namespace cortexkernel::ai::runtime
