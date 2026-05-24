#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace cortexkernel::ai::runtime {

class MemoryBudgetManager;
class ThermalGovernor;

class AdmissionController;

enum class RuntimePressure {
  normal,
  moderate,
  high,
  critical
};

enum class BatteryLevel {
  normal,
  low,
  critical,
  unknown
};

/**
 * ResourceGovernor: Central runtime governance coordinator.
 * Aggregates state from memory, thermal, battery, and scheduler managers.
 */
class ResourceGovernor {
 public:
  ResourceGovernor(std::unique_ptr<MemoryBudgetManager> memory_manager,
                   std::unique_ptr<ThermalGovernor> thermal_governor,
                   AdmissionController* admission = nullptr);
  ~ResourceGovernor() = default;

  // Non-copyable, non-movable
  ResourceGovernor(const ResourceGovernor&) = delete;
  ResourceGovernor& operator=(const ResourceGovernor&) = delete;

  // High-level runtime pressure state.
  RuntimePressure get_pressure_state() const;

  // Advice for the scheduler
  bool should_admit_request() const;
  bool should_slowdown_execution() const;

  MemoryBudgetManager& memory() const { return *memory_manager_; }
  ThermalGovernor& thermal() const { return *thermal_governor_; }

  void set_battery_level(BatteryLevel level) {
      battery_level_ = level;
  }

  void set_background_suppression(bool enabled) {
      background_suppressed_ = enabled;
  }

  void set_admission_controller(AdmissionController* admission) {
      admission_ = admission;
  }

 private:
  const std::unique_ptr<MemoryBudgetManager> memory_manager_;
  const std::unique_ptr<ThermalGovernor> thermal_governor_;
  AdmissionController* admission_ = nullptr;
  BatteryLevel battery_level_ = BatteryLevel::normal;
  bool background_suppressed_ = false;
};

}  // namespace cortexkernel::ai::runtime
