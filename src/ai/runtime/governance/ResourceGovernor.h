#pragma once

#include <atomic>
#include <memory>
#include <mutex>

namespace cortexkernel::ai::runtime {

class MemoryBudgetManager;
class ThermalGovernor;

enum class RuntimePressure { normal, moderate, high, critical };
enum class BatteryLevel { normal, low, critical, unknown };

// Central runtime governance coordinator.
// Aggregates memory, thermal, battery pressure and owns admission control.
class ResourceGovernor {
 public:
  ResourceGovernor(std::unique_ptr<MemoryBudgetManager> memory_manager,
                   std::unique_ptr<ThermalGovernor> thermal_governor);
  ~ResourceGovernor() = default;

  ResourceGovernor(const ResourceGovernor&) = delete;
  ResourceGovernor& operator=(const ResourceGovernor&) = delete;

  // High-level runtime pressure state (pure query, no side effects).
  RuntimePressure get_pressure_state() const;

  // Logs diagnostics at critical pressure. Call from scheduler dequeue path.
  void enforceResourcePolicy() const;

  bool should_admit_request() const;
  bool should_slowdown_execution() const;

  // Admission control (merged from AdmissionController).
  bool admitRequest();
  void rollbackAdmit();
  void onBeginExecute();
  void releaseRequest(bool was_executing);
  void setMaxQueueDepth(int depth);
  int queuedCount() const;
  int activeCount() const;

  MemoryBudgetManager& memory() const { return *memory_manager_; }
  ThermalGovernor& thermal() const { return *thermal_governor_; }

  void set_battery_level(BatteryLevel level) { battery_level_ = level; }

  void set_background_suppression(bool enabled) {
    background_suppressed_ = enabled;
  }

  bool is_background_suppressed() const noexcept {
    return background_suppressed_;
  }

  void clearBackgroundSuppressionIfNeeded(int remaining_count) {
    if (remaining_count <= 0) background_suppressed_ = false;
  }

 private:
  const std::unique_ptr<MemoryBudgetManager> memory_manager_;
  const std::unique_ptr<ThermalGovernor> thermal_governor_;

  BatteryLevel battery_level_ = BatteryLevel::normal;
  bool background_suppressed_ = false;

  mutable std::mutex admission_mutex_;
  int queued_count_ = 0;
  int active_count_ = 0;
  int max_queue_depth_ = 10;
};

}  // namespace cortexkernel::ai::runtime
