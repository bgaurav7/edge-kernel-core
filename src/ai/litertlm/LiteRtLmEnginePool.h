#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace edgekernel::ai::runtime {
struct RuntimeRequest;
}

namespace edgekernel::litertlm {

class LiteRtLmEngine;

struct LiteRtLmEnginePoolConfig {
  int max_loaded_engines = 3;
};

// LRU engine cache with load-dedup via shared_future.
// Replaces RuntimeModelPool (which was a backend-agnostic wrapper).
class LiteRtLmEnginePool {
 public:
  using EngineLoader = std::function<std::shared_ptr<LiteRtLmEngine>(
      const std::string& modelPath,
      const edgekernel::ai::runtime::RuntimeRequest& request)>;

  explicit LiteRtLmEnginePool(EngineLoader loader,
                              LiteRtLmEnginePoolConfig config = {});
  ~LiteRtLmEnginePool() = default;

  // Thread-safe acquire; deduplicates concurrent loads for same path. The
  // engine stays loaded at least as long as the caller keeps the pointer.
  // Returns null when loading fails, or when the limit is reached and every
  // engine is in use.
  std::shared_ptr<LiteRtLmEngine> acquireEngine(
      const std::string& modelPath,
      const edgekernel::ai::runtime::RuntimeRequest& request);

  size_t loadedEngineCount() const;

 private:
  struct EngineEntry {
    std::string model_path;
    std::shared_ptr<LiteRtLmEngine> engine;
    std::size_t size_bytes = 0;
    std::chrono::steady_clock::time_point last_used;
    std::shared_future<std::shared_ptr<LiteRtLmEngine>> load_future;
  };

  // Removes the least recently used idle entry and returns its engine, or null
  // when every engine is in use or still loading.
  std::shared_ptr<LiteRtLmEngine> evictLruIdleLocked();

  EngineLoader loader_;
  LiteRtLmEnginePoolConfig config_;
  mutable std::mutex mutex_;
  std::unordered_map<std::string, EngineEntry> entries_;
};

}  // namespace edgekernel::litertlm
