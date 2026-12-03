#include "LiteRtLmEnginePool.h"

#include <exception>
#include <future>
#include <iostream>

#include "LiteRtLmUtils.h"
#include "ai/runtime/governance/RuntimeMemoryReporter.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"

namespace edgekernel::litertlm {

namespace {

std::string poolKey(const std::string& modelPath,
                    const edgekernel::ai::runtime::RuntimeRequest& request) {
  // Distinct engine configs (text-only vs multimodal) must not share one cache
  // entry — otherwise the first load wins and later modalities stay stripped.
  return modelPath + '\1' + request.backend_config_json;
}

}  // namespace

// A caller holds an engine for as long as it keeps the shared_ptr. An entry is
// idle when the pool owns the only reference, so there is nothing to release by
// hand and nothing to forget.

LiteRtLmEnginePool::LiteRtLmEnginePool(EngineLoader loader,
                                       LiteRtLmEnginePoolConfig config)
    : loader_(std::move(loader)), config_(config) {}

std::shared_ptr<LiteRtLmEngine> LiteRtLmEnginePool::acquireEngine(
    const std::string& modelPath,
    const edgekernel::ai::runtime::RuntimeRequest& request) {
  std::promise<std::shared_ptr<LiteRtLmEngine>> promise;
  std::shared_future<std::shared_ptr<LiteRtLmEngine>> pending;
  std::shared_ptr<LiteRtLmEngine> evicted;

  const std::string key = poolKey(modelPath, request);

  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it != entries_.end()) {
      auto& entry = it->second;
      if (entry.engine) {
        entry.last_used = std::chrono::steady_clock::now();
        edgekernel::ai::runtime::RuntimeMemoryReporter::recordModelReuse(true);
        return entry.engine;
      }
      pending = entry.load_future;
    } else {
      // Entries still loading count against the limit, so that concurrent
      // loads of different models cannot exceed it.
      if (entries_.size() >= static_cast<size_t>(config_.max_loaded_engines)) {
        evicted = evictLruIdleLocked();
        if (!evicted) {
          std::cerr << "[LiteRtLmEnginePool] all engines in use, cannot load "
                    << modelPath
                    << " (max_loaded_engines=" << config_.max_loaded_engines
                    << ")\n";
          return nullptr;
        }
      }
      auto& entry = entries_[key];
      entry.model_path = modelPath;
      entry.load_future = promise.get_future().share();
    }
  }

  // Another caller is loading this engine.
  if (pending.valid()) return pending.get();

  // Free the old model before loading the new one.
  evicted.reset();
  edgekernel::ai::runtime::RuntimeMemoryReporter::recordModelReuse(false);

  std::shared_ptr<LiteRtLmEngine> engine;
  try {
    engine = loader_(modelPath, request);
  } catch (const std::exception& e) {
    std::cerr << "[LiteRtLmEnginePool] engine load failed: " << e.what()
              << "\n";
  } catch (...) {
    std::cerr << "[LiteRtLmEnginePool] engine load failed\n";
  }

  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!engine) {
      entries_.erase(key);
    } else {
      auto& entry = entries_[key];
      entry.engine = engine;
      entry.size_bytes = getModelFileSize(modelPath);
      entry.last_used = std::chrono::steady_clock::now();
      entry.load_future = {};
      edgekernel::ai::runtime::RuntimeMemoryReporter::trackModelWeights(
          modelPath, entry.size_bytes, true);
    }
  }

  promise.set_value(engine);
  return engine;
}

size_t LiteRtLmEnginePool::loadedEngineCount() const {
  std::lock_guard<std::mutex> lock(mutex_);
  size_t count = 0;
  for (const auto& [key, entry] : entries_) {
    if (entry.engine) ++count;
  }
  return count;
}

std::shared_ptr<LiteRtLmEngine> LiteRtLmEnginePool::evictLruIdleLocked() {
  auto lru = entries_.end();
  for (auto it = entries_.begin(); it != entries_.end(); ++it) {
    // Only the pool can hand out new references, and it holds mutex_, so a
    // count of one cannot rise while we look.
    if (!it->second.engine || it->second.engine.use_count() > 1) continue;
    if (lru == entries_.end() || it->second.last_used < lru->second.last_used) {
      lru = it;
    }
  }
  if (lru == entries_.end()) return nullptr;

  auto engine = std::move(lru->second.engine);
  edgekernel::ai::runtime::RuntimeMemoryReporter::trackModelWeights(
      lru->second.model_path, lru->second.size_bytes, false);
  entries_.erase(lru);
  return engine;
}

}  // namespace edgekernel::litertlm
