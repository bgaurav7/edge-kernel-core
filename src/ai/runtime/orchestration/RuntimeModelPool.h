#pragma once

#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include "absl/status/statusor.h"
#include "../interfaces/BackendInterfaces.h"

namespace cortexkernel::ai::runtime {

/**
 * RuntimeModelLease: RAII handle for a loaded model resource.
 * Automatically releases the model back to the pool when destroyed.
 */
class RuntimeModelPool;
class RuntimeModelLease {
 public:
  RuntimeModelLease() = default;
  RuntimeModelLease(std::shared_ptr<IBackendModel> model, RuntimeModelPool* pool);
  ~RuntimeModelLease();

  // Non-copyable
  RuntimeModelLease(const RuntimeModelLease&) = delete;
  RuntimeModelLease& operator=(const RuntimeModelLease&) = delete;

  // Movable
  RuntimeModelLease(RuntimeModelLease&& other) noexcept;
  RuntimeModelLease& operator=(RuntimeModelLease&& other) noexcept;

  bool isValid() const { return model_ != nullptr; }
  IBackendModel* get() const { return model_.get(); }
  std::shared_ptr<IBackendModel> shared() const { return model_; }

 private:
  std::shared_ptr<IBackendModel> model_;
  RuntimeModelPool* pool_ = nullptr;
};

struct RuntimeModelPoolConfig {
  int max_loaded_models = 3;
};

/**
 * RuntimeModelPool: Process-global model residency management.
 * Hoisted logic from LiteRtLmEnginePool to provide backend-agnostic caching.
 */
class RuntimeModelPool {
 public:
  explicit RuntimeModelPool(RuntimeModelPoolConfig config = {});
  ~RuntimeModelPool() = default;

  // Acquires a model. If not loaded, uses adapter to load it.
  absl::StatusOr<RuntimeModelLease> acquireModel(
      const std::string& modelPath, IBackendAdapter& adapter,
      const RuntimeRequest& request);

  void evictModel(const std::string& modelPath);
  void evictAllIdle();

  // Internal use by RuntimeModelLease
  void releaseModel(std::shared_ptr<IBackendModel> model);

 private:
  struct ModelEntry {
    std::shared_ptr<IBackendModel> model;
    int ref_count = 0;
    std::chrono::steady_clock::time_point last_used;
    std::shared_future<std::shared_ptr<IBackendModel>> load_future;
  };

  void evictLruIfAtCapacityLocked();

  RuntimeModelPoolConfig config_;
  mutable std::mutex mutex_;
  std::unordered_map<std::string, std::unique_ptr<ModelEntry>> entries_;
};

}  // namespace cortexkernel::ai::runtime
