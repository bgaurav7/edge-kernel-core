#pragma once

#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace cortexkernel::ai::runtime {
struct RuntimeRequest;
}

namespace cortexkernel::litertlm {

class LiteRtLmEngine;
class LiteRtLmEnginePool;

// RAII handle — keeps the engine ref-counted inside the pool.
class LiteRtLmEngineLease {
 public:
  LiteRtLmEngineLease() = default;
  LiteRtLmEngineLease(std::shared_ptr<LiteRtLmEngine> engine,
                      LiteRtLmEnginePool* pool);
  ~LiteRtLmEngineLease();

  LiteRtLmEngineLease(const LiteRtLmEngineLease&) = delete;
  LiteRtLmEngineLease& operator=(const LiteRtLmEngineLease&) = delete;
  LiteRtLmEngineLease(LiteRtLmEngineLease&&) noexcept;
  LiteRtLmEngineLease& operator=(LiteRtLmEngineLease&&) noexcept;

  bool isValid() const { return engine_ != nullptr; }
  std::shared_ptr<LiteRtLmEngine> engine() const { return engine_; }

 private:
  std::shared_ptr<LiteRtLmEngine> engine_;
  LiteRtLmEnginePool* pool_ = nullptr;
};

struct LiteRtLmEnginePoolConfig {
  int max_loaded_engines = 3;
};

// LRU engine cache with load-dedup via shared_future.
// Replaces RuntimeModelPool (which was a backend-agnostic wrapper).
class LiteRtLmEnginePool {
 public:
  using EngineLoader = std::function<std::shared_ptr<LiteRtLmEngine>(
      const std::string& modelPath,
      const cortexkernel::ai::runtime::RuntimeRequest& request)>;

  explicit LiteRtLmEnginePool(EngineLoader loader,
                              LiteRtLmEnginePoolConfig config = {});
  ~LiteRtLmEnginePool() = default;

  // Thread-safe acquire; deduplicates concurrent loads for same path.
  std::shared_ptr<LiteRtLmEngine> acquireEngine(
      const std::string& modelPath,
      const cortexkernel::ai::runtime::RuntimeRequest& request);

  void releaseEngine(std::shared_ptr<LiteRtLmEngine> engine);
  void setIdleTimeoutHint(const std::string& modelPath, int seconds);
  size_t loadedEngineCount() const;

 private:
  struct EngineEntry {
    std::shared_ptr<LiteRtLmEngine> engine;
    int ref_count = 0;
    std::chrono::steady_clock::time_point last_used;
    std::shared_future<std::shared_ptr<LiteRtLmEngine>> load_future;
    int idle_timeout_seconds = 0;
  };

  void evictLruIfAtCapacityLocked();

  EngineLoader loader_;
  LiteRtLmEnginePoolConfig config_;
  mutable std::mutex mutex_;
  std::unordered_map<std::string, std::unique_ptr<EngineEntry>> entries_;
};

}  // namespace cortexkernel::litertlm
