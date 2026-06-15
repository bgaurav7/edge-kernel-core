#include "RuntimeModelPool.h"
#include "../host/RuntimeHost.h"
#include "../governance/RuntimeMemoryReporter.h"
#include "absl/status/status.h"
#include <future>

namespace cortexkernel::ai::runtime {

RuntimeModelLease::RuntimeModelLease(std::shared_ptr<IBackendModel> model, 
                                     RuntimeModelPool* pool)
    : model_(std::move(model)), pool_(pool) {}

RuntimeModelLease::~RuntimeModelLease() {
  if (pool_ && model_) {
    pool_->releaseModel(model_);
  }
}

RuntimeModelLease::RuntimeModelLease(RuntimeModelLease&& other) noexcept
    : model_(std::move(other.model_)), pool_(other.pool_) {
  other.pool_ = nullptr;
}

RuntimeModelLease& RuntimeModelLease::operator=(RuntimeModelLease&& other) noexcept {
  if (this != &other) {
    if (pool_ && model_) pool_->releaseModel(model_);
    model_ = std::move(other.model_);
    pool_ = other.pool_;
    other.pool_ = nullptr;
  }
  return *this;
}

RuntimeModelPool::RuntimeModelPool(RuntimeModelPoolConfig config)
    : config_(config) {}

absl::StatusOr<RuntimeModelLease> RuntimeModelPool::acquireModel(
    const std::string& modelPath, IBackendAdapter& adapter,
    const RuntimeRequest& request) {
  
  std::shared_future<std::shared_ptr<IBackendModel>> future;
  std::shared_ptr<std::promise<std::shared_ptr<IBackendModel>>> promise;
  bool is_loader = false;

  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(modelPath);
    if (it != entries_.end()) {
      auto& entry = it->second;
      if (entry->model) {
        entry->ref_count++;
        entry->last_used = std::chrono::steady_clock::now();
        RuntimeMemoryReporter::recordModelReuse(true);
        return RuntimeModelLease(entry->model, this);
      }
      future = entry->load_future;
    } else {
      // Create a new entry indicating a load is in progress.
      auto entry = std::make_unique<ModelEntry>();
      promise = std::make_shared<std::promise<std::shared_ptr<IBackendModel>>>();
      future = promise->get_future().share();
      entry->load_future = future;
      entries_[modelPath] = std::move(entry);
      is_loader = true;
    }
  }

  if (!is_loader) {
    // Wait for the other thread to finish loading.
    auto model = future.get();
    if (!model) return absl::InternalError("Model load failed concurrently");
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(modelPath);
    if (it != entries_.end() && it->second->model == model) {
        it->second->ref_count++;
        it->second->last_used = std::chrono::steady_clock::now();
        return RuntimeModelLease(it->second->model, this);
    }
    return absl::InternalError("Model entry disappeared during concurrent load");
  }

  // We are the loader thread.
  RuntimeMemoryReporter::recordModelReuse(false);
  
  auto model = adapter.loadModel(modelPath, request);
  
  if (!model) {
    // Load failed. Clean up and notify waiters.
    promise->set_value(nullptr);
    std::lock_guard<std::mutex> lock(mutex_);
    entries_.erase(modelPath);
    return absl::InternalError("Failed to load model via adapter");
  }

  // Load succeeded.
  promise->set_value(model);

  {
    std::lock_guard<std::mutex> lock(mutex_);
    // We must respect the max_loaded_models limit.
    evictLruIfAtCapacityLocked();
    
    auto it = entries_.find(modelPath);
    if (it != entries_.end()) {
      auto& entry = it->second;
      entry->model = model;
      entry->ref_count = 1;
      entry->last_used = std::chrono::steady_clock::now();
      // Clear the future since it's now loaded
      entry->load_future = {};
    }
    
    // Phase 4: Track residency memory
    RuntimeMemoryReporter::trackModelWeights(modelPath, model->memoryUsageBytes(), true);
  }

  return RuntimeModelLease(model, this);
}

void RuntimeModelPool::releaseModel(std::shared_ptr<IBackendModel> model) {
  if (!model) return;
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(model->modelId());
  if (it != entries_.end() && it->second->model == model) {
    if (it->second->ref_count > 0) {
      it->second->ref_count--;
      it->second->last_used = std::chrono::steady_clock::now();
    }
  }
}

void RuntimeModelPool::evictModel(const std::string& modelPath) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(modelPath);
  if (it != entries_.end() && it->second->model && it->second->ref_count == 0) {
    auto model = it->second->model;
    RuntimeMemoryReporter::trackModelWeights(modelPath, model->memoryUsageBytes(), false);
    entries_.erase(it);
  }
}

void RuntimeModelPool::evictAllIdle() {
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto it = entries_.begin(); it != entries_.end(); ) {
    if (it->second->model && it->second->ref_count == 0) {
      auto model = it->second->model;
      RuntimeMemoryReporter::trackModelWeights(it->first, model->memoryUsageBytes(), false);
      it = entries_.erase(it);
    } else {
      ++it;
    }
  }
}

void RuntimeModelPool::evictLruIfAtCapacityLocked() {
  // Count only fully loaded models towards capacity.
  size_t loaded_count = 0;
  for (const auto& kv : entries_) {
    if (kv.second->model) loaded_count++;
  }

  if (loaded_count < static_cast<size_t>(config_.max_loaded_models)) {
    return;
  }

  std::string lru_path;
  std::chrono::steady_clock::time_point oldest = std::chrono::steady_clock::now();
  std::shared_ptr<IBackendModel> lru_model;

  for (const auto& [path, entry] : entries_) {
    if (entry->model && entry->ref_count == 0 && entry->last_used < oldest) {
      oldest = entry->last_used;
      lru_path = path;
      lru_model = entry->model;
    }
  }

  if (!lru_path.empty()) {
    RuntimeMemoryReporter::trackModelWeights(lru_path, lru_model->memoryUsageBytes(), false);
    entries_.erase(lru_path);
  }
}

}  // namespace cortexkernel::ai::runtime
