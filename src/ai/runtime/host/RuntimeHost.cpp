#include "RuntimeHost.h"

#include "../governance/DeviceConstraints.h"
#include "../governance/MemoryBudgetManager.h"
#include "../governance/ResourceGovernor.h"
#include "../governance/ThermalGovernor.h"
#include "../governance/ThermalPlatformMonitor.h"
#include "../orchestration/ModelOrchestrator.h"
#include "../scheduler/GlobalInferenceScheduler.h"
#include "../sessions/SessionCoordinator.h"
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
    : sessions_(std::make_unique<SessionCoordinator>()),
      scheduler_(std::make_unique<GlobalInferenceScheduler>()),
      telemetry_(std::make_unique<TelemetryManager>()),
      diagnostics_(std::make_unique<DiagnosticsProvider>()),
      orchestrator_(std::make_unique<ModelOrchestrator>()),
      gpu_health_(std::make_unique<GpuHealthState>()) {
  auto thermal = std::make_unique<ThermalGovernor>(telemetry_.get());
  auto memory = std::make_unique<MemoryBudgetManager>();
  governor_ = std::make_unique<ResourceGovernor>(std::move(memory),
                                                  std::move(thermal));
}

RuntimeHost::~RuntimeHost() { shutdown(); }

void RuntimeHost::initialize() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (initialized_) return;
  if (registration_policy_) {
    registration_policy_->registerBackends(*orchestrator_);
  }
  if constexpr (kEnablePlatformThermalMonitor) {
    thermal_platform_monitor_ensure_started();
  }
  gpu_health_->probePlatformGpuEnvironment();
  initialized_ = true;
}

void RuntimeHost::configureDeviceConstraints(const DeviceConstraints& c) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (c.memory_budget_bytes > 0) {
    governor_->memory().setLimit(c.memory_budget_bytes);
  } else if (c.device_class == DeviceConstraints::DeviceClass::LOW_END) {
    governor_->memory().setLimit(512UL * 1024 * 1024);
  } else if (c.device_class == DeviceConstraints::DeviceClass::HIGH_END) {
    governor_->memory().setLimit(8UL * 1024 * 1024 * 1024);
  } else if (c.device_class == DeviceConstraints::DeviceClass::MID_RANGE) {
    governor_->memory().setLimit(6UL * 1024 * 1024 * 1024);
  }
  if (c.max_queue_depth > 0) {
    governor_->setMaxQueueDepth(c.max_queue_depth);
  } else if (c.device_class == DeviceConstraints::DeviceClass::LOW_END) {
    governor_->setMaxQueueDepth(4);
  } else if (c.device_class == DeviceConstraints::DeviceClass::HIGH_END) {
    governor_->setMaxQueueDepth(20);
  }
}

void RuntimeHost::setBackend(std::unique_ptr<IBackendAdapter> backend) {
  // Register with permissive default capabilities for single-backend backward
  // compatibility. Adapters handle modality fallback internally; routing should
  // not disqualify the only registered adapter before it gets a chance to run.
  BackendCapabilities caps;
  caps.backendId                = backend->backendId();
  caps.supportsStreaming         = true;
  caps.supportsVision            = true;
  caps.supportsAudio             = true;
  caps.supportsEmbeddings        = true;
  caps.supportsStructuredOutput  = true;
  caps.supportsTools             = true;
  caps.supportsThinking          = true;
  std::lock_guard<std::mutex> lock(mutex_);
  orchestrator_->registerAdapter(std::move(backend), caps);
}

void RuntimeHost::setRegistrationPolicy(
    std::unique_ptr<IBackendRegistrationPolicy> policy) {
  std::lock_guard<std::mutex> lock(mutex_);
  registration_policy_ = std::move(policy);
  // If already initialized, apply the policy immediately (late registration).
  if (initialized_) {
    registration_policy_->registerBackends(*orchestrator_);
  }
}

bool RuntimeHost::hasBackend() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return orchestrator_->hasAdapters();
}

void RuntimeHost::shutdown() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!initialized_) return;
  if constexpr (kEnablePlatformThermalMonitor) {
    thermal_platform_monitor_stop();
  }
  if (scheduler_) scheduler_->shutdown();
  initialized_ = false;
}

SessionCoordinator& RuntimeHost::sessions()           { return *sessions_; }
GlobalInferenceScheduler& RuntimeHost::scheduler()    { return *scheduler_; }
ResourceGovernor& RuntimeHost::governor()             { return *governor_; }
TelemetryManager& RuntimeHost::telemetry()            { return *telemetry_; }
DiagnosticsProvider& RuntimeHost::diagnostics()       { return *diagnostics_; }
ModelOrchestrator& RuntimeHost::orchestrator()        { return *orchestrator_; }
GpuHealthState& RuntimeHost::gpuHealth()              { return *gpu_health_; }

IBackendAdapter& RuntimeHost::backend() {
  auto primary = orchestrator_->primaryAdapter();
  if (!primary) {
    // Programming error: setBackend() or registerAdapter() must be called first.
    std::terminate();
  }
  return *primary;
}

void RuntimeHost::resetForTest() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (scheduler_) scheduler_->shutdown();
  sessions_     = std::make_unique<SessionCoordinator>();
  scheduler_    = std::make_unique<GlobalInferenceScheduler>();
  telemetry_    = std::make_unique<TelemetryManager>();
  diagnostics_  = std::make_unique<DiagnosticsProvider>();
  orchestrator_ = std::make_unique<ModelOrchestrator>();
  gpu_health_   = std::make_unique<GpuHealthState>();
  auto thermal = std::make_unique<ThermalGovernor>(telemetry_.get());
  auto memory = std::make_unique<MemoryBudgetManager>();
  governor_ = std::make_unique<ResourceGovernor>(std::move(memory),
                                                  std::move(thermal));
  initialized_ = true;
}

}  // namespace cortexkernel::ai::runtime
