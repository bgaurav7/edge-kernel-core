#pragma once

#include <mutex>

namespace cortexkernel::ai::runtime {

enum class ThermalState {
  NOMINAL,
  FAIR,
  SERIOUS,
  CRITICAL,
  EMERGENCY,
  SHUTDOWN
};

/**
 * ThermalSnapshot: Discrete record of thermal state and ADPF headroom.
 */
struct ThermalSnapshot {
  ThermalState state = ThermalState::NOMINAL;
  float headroom = 0.0f;
  bool headroom_valid = false;
};

class TelemetryManager;

/**
 * ThermalGovernor: Graceful runtime adaptation to mobile device heat.
 */
class ThermalGovernor {
 public:
  explicit ThermalGovernor(TelemetryManager* telemetry = nullptr);

  ThermalState getState() const { return getSnapshot().state; }
  ThermalSnapshot getSnapshot() const;

  // Platform-specific updates
  void update(ThermalSnapshot snapshot);

  // Throttling advice
  bool shouldSlowdown() const;
  bool shouldRejectRequests() const;

 private:
  TelemetryManager* telemetry_;
  mutable std::mutex mutex_;
  ThermalSnapshot snapshot_;
};

}  // namespace cortexkernel::ai::runtime
