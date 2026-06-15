#include "ResourceGovernor.h"
#include "MemoryBudgetManager.h"
#include "ThermalGovernor.h"
#include "AdmissionController.h"
#include "../telemetry/DiagnosticsProvider.h"
#include "../telemetry/RuntimeTelemetryIds.h"
#include "../host/RuntimeHost.h"
#include "../orchestration/ModelOrchestrator.h"
#include "../orchestration/RuntimeModelPool.h"

#include <algorithm>

namespace cortexkernel::ai::runtime {

ResourceGovernor::ResourceGovernor(
    std::unique_ptr<MemoryBudgetManager> memory_manager,
    std::unique_ptr<ThermalGovernor> thermal_governor,
    AdmissionController* admission)
    : memory_manager_(std::move(memory_manager)),
      thermal_governor_(std::move(thermal_governor)),
      admission_(admission) {}

RuntimePressure ResourceGovernor::get_pressure_state() const {
  const auto mem_state = memory_manager_->getPressureState();
  const auto& thermal_snapshot = thermal_governor_->getSnapshot();
  const auto thermal_state = thermal_snapshot.state;
  
  // Phase 3: Scheduler pressure (queue depth)
  bool high_scheduler_pressure = false;
  if (admission_ && admission_->queuedCount() > 5) {
    high_scheduler_pressure = true;
  }

  // Phase 3: Thermal headroom (Android ADPF guidelines)
  bool critical_headroom = false;
  bool high_headroom = false;
  if (thermal_snapshot.headroom_valid) {
    if (thermal_snapshot.headroom > 0.95f) {
      critical_headroom = true;
    } else if (thermal_snapshot.headroom > 0.85f) {
      high_headroom = true;
    }
  }

  // Mapping logic: highest pressure wins
  RuntimePressure result = RuntimePressure::normal;
  if (mem_state == MemoryPressure::CRITICAL || 
      thermal_state >= ThermalState::EMERGENCY ||
      battery_level_ == BatteryLevel::critical ||
      critical_headroom) {
    result = RuntimePressure::critical;
  } else if (mem_state == MemoryPressure::HIGH || 
      thermal_state == ThermalState::CRITICAL ||
      high_scheduler_pressure ||
      battery_level_ == BatteryLevel::low ||
      high_headroom ||
      background_suppressed_) {
    result = RuntimePressure::high;
  } else if (mem_state == MemoryPressure::MODERATE || 
      thermal_state == ThermalState::SERIOUS) {
    result = RuntimePressure::moderate;
  }
  
  if (result == RuntimePressure::critical) {
      // Phase 3: Log memory snapshot on critical transition
      RuntimeHost::instance().diagnostics().log_event(
          telemetry::diagnostic::kGovernancePressureCritical,
          "memory_snapshot: " + memory_manager_->get_snapshot_string());

      // Phase 4: Evict idle models on critical pressure
      RuntimeHost::instance().orchestrator().pool().evictAllIdle();
  }

  return result;
}

bool ResourceGovernor::should_admit_request() const {
  const auto pressure = get_pressure_state();
  return pressure != RuntimePressure::critical;
}

bool ResourceGovernor::should_slowdown_execution() const {
  const auto pressure = get_pressure_state();
  return pressure >= RuntimePressure::high;
}

}  // namespace cortexkernel::ai::runtime
