#include "MemoryBudgetManager.h"

namespace edgekernel::ai::runtime {

void MemoryBudgetManager::trackAllocation(MemoryCategory category,
                                          size_t bytes) {
  std::lock_guard<std::mutex> lock(mutex_);
  usage_[category] += bytes;
  total_usage_ += bytes;
}

void MemoryBudgetManager::trackDeallocation(MemoryCategory category,
                                            size_t bytes) {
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

namespace {

MemoryPressure pressureFromRatio(double ratio) {
  if (ratio > 0.9) return MemoryPressure::CRITICAL;
  if (ratio > 0.7) return MemoryPressure::HIGH;
  if (ratio > 0.5) return MemoryPressure::MODERATE;
  return MemoryPressure::NORMAL;
}

}  // namespace

MemoryPressure MemoryBudgetManager::getPressureState() const {
  std::lock_guard<std::mutex> lock(mutex_);
  if (limit_ == 0) return MemoryPressure::NORMAL;
  return pressureFromRatio(static_cast<double>(total_usage_) /
                           static_cast<double>(limit_));
}

MemoryPressure MemoryBudgetManager::getOperationalPressureState() const {
  std::lock_guard<std::mutex> lock(mutex_);
  if (limit_ == 0) return MemoryPressure::NORMAL;
  size_t operational = total_usage_;
  const auto it = usage_.find(MemoryCategory::MODEL_WEIGHTS);
  if (it != usage_.end() && operational >= it->second) {
    operational -= it->second;
  } else if (it != usage_.end()) {
    operational = 0;
  }
  return pressureFromRatio(static_cast<double>(operational) /
                           static_cast<double>(limit_));
}

void MemoryBudgetManager::setLimit(size_t limit_bytes) {
  std::lock_guard<std::mutex> lock(mutex_);
  limit_ = limit_bytes;
}

}  // namespace edgekernel::ai::runtime
