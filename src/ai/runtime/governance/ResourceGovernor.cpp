#include "ResourceGovernor.h"

#include <algorithm>

#include "../host/RuntimeHost.h"
#include "../telemetry/DiagnosticsProvider.h"
#include "../telemetry/RuntimeTelemetryIds.h"
#include "MemoryBudgetManager.h"
#include "ThermalGovernor.h"

namespace edgekernel::ai::runtime {

ResourceGovernor::ResourceGovernor(
    std::unique_ptr<MemoryBudgetManager> memory_manager,
    std::unique_ptr<ThermalGovernor> thermal_governor)
    : memory_manager_(std::move(memory_manager)),
      thermal_governor_(std::move(thermal_governor)) {}

RuntimePressure ResourceGovernor::get_pressure_state() const {
  const auto mem_state = memory_manager_->getPressureState();
  const auto& thermal_snapshot = thermal_governor_->getSnapshot();
  const auto thermal_state = thermal_snapshot.state;

  bool high_scheduler_pressure = false;
  {
    std::lock_guard<std::mutex> lock(admission_mutex_);
    const int threshold = std::max(1, max_queue_depth_ / 2);
    if (queued_count_ > threshold) high_scheduler_pressure = true;
  }

  bool critical_headroom = false;
  bool high_headroom = false;
  if (thermal_snapshot.headroom_valid) {
    if (thermal_snapshot.headroom > 0.95f)
      critical_headroom = true;
    else if (thermal_snapshot.headroom > 0.85f)
      high_headroom = true;
  }

  if (mem_state == MemoryPressure::CRITICAL ||
      thermal_state >= ThermalState::EMERGENCY ||
      battery_level_ == BatteryLevel::critical || critical_headroom) {
    return RuntimePressure::critical;
  }
  if (mem_state == MemoryPressure::HIGH ||
      thermal_state == ThermalState::CRITICAL || high_scheduler_pressure ||
      battery_level_ == BatteryLevel::low || high_headroom ||
      background_suppressed_) {
    return RuntimePressure::high;
  }
  if (mem_state == MemoryPressure::MODERATE ||
      thermal_state == ThermalState::SERIOUS) {
    return RuntimePressure::moderate;
  }
  return RuntimePressure::normal;
}

void ResourceGovernor::enforceResourcePolicy() const {
  // Compute pressure once; reused by should_slowdown_execution() on same
  // thread.
  const auto pressure = get_pressure_state();
  if (pressure == RuntimePressure::critical) {
    RuntimeHost::instance().diagnostics().log_event(
        telemetry::diagnostic::kGovernancePressureCritical,
        {{"memory", memory_manager_->get_snapshot_string()}});
  }
}

bool ResourceGovernor::should_admit_request() const {
  if (thermal_governor_->shouldRejectRequests()) return false;
  if (memory_manager_->getOperationalPressureState() ==
      MemoryPressure::CRITICAL)
    return false;
  const auto& snap = thermal_governor_->getSnapshot();
  if (snap.state >= ThermalState::EMERGENCY) return false;
  if (snap.headroom_valid && snap.headroom > 0.95f) return false;
  if (battery_level_ == BatteryLevel::critical) return false;
  return true;
}

bool ResourceGovernor::should_slowdown_execution() const {
  return get_pressure_state() >= RuntimePressure::high;
}

// ---------------------------------------------------------------------------
// Admission control (merged from AdmissionController)
// ---------------------------------------------------------------------------

bool ResourceGovernor::admitRequest() {
  if (!should_admit_request()) return false;
  std::lock_guard<std::mutex> lock(admission_mutex_);
  if (queued_count_ >= max_queue_depth_) return false;
  queued_count_++;
  return true;
}

void ResourceGovernor::rollbackAdmit() {
  std::lock_guard<std::mutex> lock(admission_mutex_);
  if (queued_count_ > 0) queued_count_--;
}

void ResourceGovernor::onBeginExecute() {
  std::lock_guard<std::mutex> lock(admission_mutex_);
  if (queued_count_ > 0) queued_count_--;
  active_count_++;
}

void ResourceGovernor::releaseRequest(bool was_executing) {
  std::lock_guard<std::mutex> lock(admission_mutex_);
  if (was_executing) {
    if (active_count_ > 0) active_count_--;
  } else {
    if (queued_count_ > 0) queued_count_--;
  }
}

void ResourceGovernor::setMaxQueueDepth(int depth) {
  std::lock_guard<std::mutex> lock(admission_mutex_);
  max_queue_depth_ = std::max(1, depth);
}

int ResourceGovernor::queuedCount() const {
  std::lock_guard<std::mutex> lock(admission_mutex_);
  return queued_count_;
}

int ResourceGovernor::activeCount() const {
  std::lock_guard<std::mutex> lock(admission_mutex_);
  return active_count_;
}

}  // namespace edgekernel::ai::runtime
