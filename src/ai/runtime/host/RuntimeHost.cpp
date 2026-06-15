#include "RuntimeHost.h"

#include "../events/RuntimeEventBus.h"
#include "../governance/AdmissionController.h"
#include "../governance/DeviceConstraints.h"
#include "../governance/MemoryBudgetManager.h"
#include "../governance/ResourceGovernor.h"
#include "../governance/ThermalGovernor.h"
#include "../scheduler/GlobalInferenceScheduler.h"
#include "../sessions/SessionCoordinator.h"
#include "../governance/ThermalPlatformMonitor.h"
#include "../telemetry/DiagnosticsProvider.h"
#include "../telemetry/TelemetryManager.h"
#include "../orchestration/ModelOrchestrator.h"
#include "../orchestration/BackendCapabilityRegistry.h"
#include "../orchestration/RuntimeModelPool.h"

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

  // Phase 4 Orchestration
  auto registry = std::make_unique<BackendCapabilityRegistry>();
  auto pool = std::make_unique<RuntimeModelPool>();
  
  orchestrator_ = std::make_unique<ModelOrchestrator>(
      std::move(registry), std::move(pool));
}

RuntimeHost::~RuntimeHost() { shutdown(); }

void RuntimeHost::initialize() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (initialized_) return;
  if constexpr (kEnablePlatformThermalMonitor) {
    thermal_platform_monitor_ensure_started();
  }
  
  if (registration_policy_) {
    orchestrator_->registry().clear();
    registration_policy_->registerBackends(orchestrator_->registry());
  }
  
  initialized_ = true;
}

void RuntimeHost::configureDeviceConstraints(const DeviceConstraints& constraints) {
  std::lock_guard<std::mutex> lock(mutex_);

  if (constraints.memory_budget_bytes > 0) {
    governor_->memory().setLimit(constraints.memory_budget_bytes);
  } else if (constraints.device_class == DeviceConstraints::DeviceClass::LOW_END) {
    governor_->memory().setLimit(512UL * 1024 * 1024);   // 512 MB
  } else if (constraints.device_class == DeviceConstraints::DeviceClass::HIGH_END) {
    governor_->memory().setLimit(4UL * 1024 * 1024 * 1024);  // 4 GB
  }
  // MID_RANGE keeps the built-in 1 GB default.

  if (constraints.max_queue_depth > 0) {
    admission_->setMaxQueueDepth(constraints.max_queue_depth);
  } else if (constraints.device_class == DeviceConstraints::DeviceClass::LOW_END) {
    admission_->setMaxQueueDepth(4);
  } else if (constraints.device_class == DeviceConstraints::DeviceClass::HIGH_END) {
    admission_->setMaxQueueDepth(20);
  }
}

void RuntimeHost::setRegistrationPolicy(std::unique_ptr<IBackendRegistrationPolicy> policy) {
  std::lock_guard<std::mutex> lock(mutex_);
  registration_policy_ = std::move(policy);
  if (initialized_) {
    orchestrator_->registry().clear();
    if (registration_policy_) {
      registration_policy_->registerBackends(orchestrator_->registry());
    }
  }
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
ModelOrchestrator& RuntimeHost::orchestrator() { return *orchestrator_; }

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

  auto registry = std::make_unique<BackendCapabilityRegistry>();
  auto pool = std::make_unique<RuntimeModelPool>();

  orchestrator_ = std::make_unique<ModelOrchestrator>(std::move(registry), std::move(pool));
  
  if (registration_policy_) {
    registration_policy_->registerBackends(orchestrator_->registry());
  }
  
  initialized_ = true;
}

}  // namespace cortexkernel::ai::runtime
