#include "MemoryBudgetManager.h"

namespace cortexkernel::ai::runtime {

void MemoryBudgetManager::trackAllocation(MemoryCategory category, size_t bytes) {
  std::lock_guard<std::mutex> lock(mutex_);
  usage_[category] += bytes;
  total_usage_ += bytes;
}

void MemoryBudgetManager::trackDeallocation(MemoryCategory category, size_t bytes) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (usage_[category] >= bytes) {
    usage_[category] -= bytes;
  } else {
    usage_[category] = 0;
  }
  
  if (total_usage_ >= bytes) {
    total_usage_ -= bytes;
  } else {
    total_usage_ = 0;
  }
}

size_t MemoryBudgetManager::getTotalUsage() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return total_usage_;
}

size_t MemoryBudgetManager::getUsage(MemoryCategory category) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = usage_.find(category);
  if (it != usage_.end()) return it->second;
  return 0;
}

MemoryPressure MemoryBudgetManager::getPressureState() const {
  std::lock_guard<std::mutex> lock(mutex_);
  double ratio = static_cast<double>(total_usage_) / limit_;
  if (ratio > 0.9) return MemoryPressure::CRITICAL;
  if (ratio > 0.7) return MemoryPressure::HIGH;
  if (ratio > 0.5) return MemoryPressure::MODERATE;
  return MemoryPressure::NORMAL;
}

void MemoryBudgetManager::setLimit(size_t limit_bytes) {
  std::lock_guard<std::mutex> lock(mutex_);
  limit_ = limit_bytes;
}

}  // namespace cortexkernel::ai::runtime
