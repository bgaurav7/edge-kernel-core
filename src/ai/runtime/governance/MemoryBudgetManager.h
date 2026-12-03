#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>

namespace edgekernel::ai::runtime {

enum class MemoryPressure { NORMAL, MODERATE, HIGH, CRITICAL };

enum class MemoryCategory {
  MODEL_WEIGHTS,
  KV_CACHE,
  MULTIMODAL_BUFFERS,
  EMBEDDINGS,
  SCRATCH,
  TEMPORARY
};

/**
 * Canonical runtime memory accounting system.
 * Not for malloc tracking, but for high-level runtime budget management.
 */
class MemoryBudgetManager {
 public:
  MemoryBudgetManager() = default;

  void trackAllocation(MemoryCategory category, size_t bytes);
  void trackDeallocation(MemoryCategory category, size_t bytes);

  size_t getTotalUsage() const;
  size_t getUsage(MemoryCategory category) const;

  MemoryPressure getPressureState() const;

  // Pressure from KV cache, multimodal buffers, and scratch only. Model weights
  // are treated as sunk cost once loaded — they must not block new inference.
  MemoryPressure getOperationalPressureState() const;

  std::string get_snapshot_string() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string s = "total=" + std::to_string(total_usage_) + " ";
    for (const auto& [cat, bytes] : usage_) {
      s += std::to_string(static_cast<int>(cat)) + "=" + std::to_string(bytes) +
           " ";
    }
    return s;
  }

  void setLimit(size_t limit_bytes);

 private:
  mutable std::mutex mutex_;
  std::unordered_map<MemoryCategory, size_t> usage_;
  size_t total_usage_ = 0;
  size_t limit_ = size_t{1024} * 1024 * 1024;  // Default 1GB
};

}  // namespace edgekernel::ai::runtime
