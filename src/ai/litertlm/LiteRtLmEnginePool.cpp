#include "LiteRtLmEnginePool.h"

#include <future>

#include "LiteRtLmUtils.h"
#include "ai/runtime/governance/RuntimeMemoryReporter.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"

namespace cortexkernel::litertlm {

namespace {

std::string poolKey(const std::string& modelPath,
                    const cortexkernel::ai::runtime::RuntimeRequest& request) {
  // Distinct engine configs (text-only vs multimodal) must not share one cache
  // entry — otherwise the first load wins and later modalities stay stripped.
  return modelPath + '\1' + request.backend_config_json;
}

}  // namespace

// ---------------------------------------------------------------------------
// LiteRtLmEngineLease
// ---------------------------------------------------------------------------

LiteRtLmEngineLease::LiteRtLmEngineLease(std::shared_ptr<LiteRtLmEngine> engine,
                                         LiteRtLmEnginePool* pool)
    : engine_(std::move(engine)), pool_(pool) {}

LiteRtLmEngineLease::~LiteRtLmEngineLease() {
  if (pool_ && engine_) {
    pool_->releaseEngine(engine_);
  }
}

LiteRtLmEngineLease::LiteRtLmEngineLease(LiteRtLmEngineLease&& o) noexcept
    : engine_(std::move(o.engine_)), pool_(o.pool_) {
  o.pool_ = nullptr;
}

LiteRtLmEngineLease& LiteRtLmEngineLease::operator=(
    LiteRtLmEngineLease&& o) noexcept {
  if (this != &o) {
    if (pool_ && engine_) pool_->releaseEngine(engine_);
    engine_ = std::move(o.engine_);
    pool_ = o.pool_;
    o.pool_ = nullptr;
  }
  return *this;
}

// ---------------------------------------------------------------------------
// LiteRtLmEnginePool
// ---------------------------------------------------------------------------

LiteRtLmEnginePool::LiteRtLmEnginePool(EngineLoader loader,
                                       LiteRtLmEnginePoolConfig config)
    : loader_(std::move(loader)), config_(config) {}

std::shared_ptr<LiteRtLmEngine> LiteRtLmEnginePool::acquireEngine(
    const std::string& modelPath,
    const cortexkernel::ai::runtime::RuntimeRequest& request) {
  std::shared_future<std::shared_ptr<LiteRtLmEngine>> future;
  std::shared_ptr<std::promise<std::shared_ptr<LiteRtLmEngine>>> promise;
  bool is_loader = false;

  const std::string key = poolKey(modelPath, request);

  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it != entries_.end()) {
      auto& entry = *it->second;
      if (entry.engine) {
        entry.ref_count++;
        entry.last_used = std::chrono::steady_clock::now();
        cortexkernel::ai::runtime::RuntimeMemoryReporter::recordModelReuse(true);
        return entry.engine;
      }
      future = entry.load_future;
    } else {
      auto entry = std::make_unique<EngineEntry>();
      promise = std::make_shared<std::promise<std::shared_ptr<LiteRtLmEngine>>>();
      future = promise->get_future().share();
      entry->load_future = future;
      entries_[key] = std::move(entry);
      is_loader = true;
    }
  }

  if (!is_loader) {
    auto engine = future.get();
    if (!engine) return nullptr;
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& [key, entry] : entries_) {
      if (entry->engine == engine) {
        entry->ref_count++;
        entry->last_used = std::chrono::steady_clock::now();
        return engine;
      }
    }
    return nullptr;
  }

  cortexkernel::ai::runtime::RuntimeMemoryReporter::recordModelReuse(false);

  auto engine = loader_(modelPath, request);

  if (!engine) {
    promise->set_value(nullptr);
    std::lock_guard<std::mutex> lock(mutex_);
    entries_.erase(key);
    return nullptr;
  }

  {
    std::lock_guard<std::mutex> lock(mutex_);
    evictLruIfAtCapacityLocked();
    auto it = entries_.find(key);
    if (it != entries_.end()) {
      auto& entry = *it->second;
      entry.engine = engine;
      entry.ref_count = 1;
      entry.last_used = std::chrono::steady_clock::now();
      entry.load_future = {};
    }
    cortexkernel::ai::runtime::RuntimeMemoryReporter::trackModelWeights(
        modelPath, getModelFileSize(modelPath), true);
  }

  promise->set_value(engine);
  return engine;
}

void LiteRtLmEnginePool::releaseEngine(std::shared_ptr<LiteRtLmEngine> engine) {
  if (!engine) return;
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto& [path, entry] : entries_) {
    if (entry->engine == engine) {
      if (entry->ref_count > 0) {
        entry->ref_count--;
        entry->last_used = std::chrono::steady_clock::now();
      }
      return;
    }
  }
}

void LiteRtLmEnginePool::setIdleTimeoutHint(const std::string& modelPath,
                                            int seconds) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(modelPath);
  if (it != entries_.end()) {
    it->second->idle_timeout_seconds = seconds;
  }
}

size_t LiteRtLmEnginePool::loadedEngineCount() const {
  std::lock_guard<std::mutex> lock(mutex_);
  size_t count = 0;
  for (const auto& [path, entry] : entries_) {
    if (entry->engine) ++count;
  }
  return count;
}

void LiteRtLmEnginePool::evictLruIfAtCapacityLocked() {
  size_t loaded = 0;
  for (const auto& [path, entry] : entries_) {
    if (entry->engine) ++loaded;
  }
  if (loaded < static_cast<size_t>(config_.max_loaded_engines)) return;

  std::string lru_path;
  auto oldest = std::chrono::steady_clock::now();
  std::shared_ptr<LiteRtLmEngine> lru_engine;

  for (const auto& [path, entry] : entries_) {
    if (entry->engine && entry->ref_count == 0 && entry->last_used < oldest) {
      oldest = entry->last_used;
      lru_path = path;
      lru_engine = entry->engine;
    }
  }

  if (!lru_path.empty()) {
    cortexkernel::ai::runtime::RuntimeMemoryReporter::trackModelWeights(
        lru_path, getModelFileSize(lru_path), false);
    entries_.erase(lru_path);
  }
}

}  // namespace cortexkernel::litertlm
