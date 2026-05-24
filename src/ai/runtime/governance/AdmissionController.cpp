#include "AdmissionController.h"
#include "ResourceGovernor.h"
#include "ThermalGovernor.h"

namespace cortexkernel::ai::runtime {

AdmissionController::AdmissionController(ResourceGovernor* governor,
                                         ThermalGovernor* thermal)
    : governor_(governor), thermal_(thermal) {}

bool AdmissionController::admitRequest() {
  if (governor_ && !governor_->should_admit_request()) {
    return false;
  }

  if (thermal_ && thermal_->shouldRejectRequests()) {
    return false;
  }

  std::lock_guard<std::mutex> lock(mutex_);
  if (queued_count_ >= max_queue_depth_) {
    return false;
  }
  
  queued_count_++;
  return true;
}

bool AdmissionController::isMemoryPressureHigh() const {
  if (!governor_) return false;
  return governor_->get_pressure_state() >= RuntimePressure::high;
}

bool AdmissionController::isThermalThrottled() const {
  if (!thermal_) return false;
  return thermal_->shouldSlowdown();
}

}  // namespace cortexkernel::ai::runtime
