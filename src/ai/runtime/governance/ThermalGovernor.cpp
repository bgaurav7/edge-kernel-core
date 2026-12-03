#include "ThermalGovernor.h"

#include "../telemetry/RuntimeTelemetryIds.h"
#include "../telemetry/TelemetryManager.h"

namespace edgekernel::ai::runtime {

ThermalGovernor::ThermalGovernor(TelemetryManager* telemetry)
    : telemetry_(telemetry) {}

ThermalSnapshot ThermalGovernor::getSnapshot() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return snapshot_;
}

void ThermalGovernor::update(ThermalSnapshot snapshot) {
  std::lock_guard<std::mutex> lock(mutex_);
  snapshot_ = snapshot;
  if (telemetry_) {
    telemetry_->record_gauge(telemetry::metric::kGovernanceThermalState,
                             static_cast<double>(snapshot.state));
    if (snapshot.headroom_valid) {
      telemetry_->record_gauge(telemetry::metric::kGovernanceThermalHeadroom,
                               static_cast<double>(snapshot.headroom));
    }
  }
}

bool ThermalGovernor::shouldSlowdown() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return snapshot_.state >= ThermalState::SERIOUS ||
         (snapshot_.headroom_valid && snapshot_.headroom > 0.85f);
}

bool ThermalGovernor::shouldRejectRequests() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return snapshot_.state >= ThermalState::CRITICAL ||
         (snapshot_.headroom_valid && snapshot_.headroom > 0.95f);
}

}  // namespace edgekernel::ai::runtime
