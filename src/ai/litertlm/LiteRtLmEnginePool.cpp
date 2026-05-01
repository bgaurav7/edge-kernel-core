#include "LiteRtLmEnginePool.h"

#ifdef CK_WITH_LITERTLM
#include "LiteRtLmUtils.h"

#include "runtime/engine/engine_factory.h"
#include "runtime/engine/engine_settings.h"

#include "absl/log/log.h"

#include <cassert>
#include <optional>
#include <stdexcept>
#include <thread>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace cortexkernel::litertlm {

// ─── LiteRtLmEngineKey ────────────────────────────────────────────────────────

bool LiteRtLmEngineKey::operator==(const LiteRtLmEngineKey& o) const noexcept {
  return modelPath == o.modelPath && accelerator == o.accelerator &&
         enableVision == o.enableVision && enableAudio == o.enableAudio &&
         visionAccelerator == o.visionAccelerator &&
         audioAccelerator == o.audioAccelerator;
}

LiteRtLmEngineKey LiteRtLmEngineKey::fromConfig(const EngineConfig& config) {
  return {config.modelPath,        config.accelerator,
          config.enableVision,     config.enableAudio,
          config.visionAccelerator, config.audioAccelerator};
}

std::size_t LiteRtLmEngineKeyHash::operator()(const LiteRtLmEngineKey& k) const noexcept {
  std::size_t h = std::hash<std::string>{}(k.modelPath);
  h ^= std::hash<int>{}(static_cast<int>(k.accelerator)) + 0x9e3779b9 + (h << 6) + (h >> 2);
  h ^= std::hash<bool>{}(k.enableVision) + 0x9e3779b9 + (h << 6) + (h >> 2);
  h ^= std::hash<bool>{}(k.enableAudio) + 0x9e3779b9 + (h << 6) + (h >> 2);
  h ^= std::hash<int>{}(static_cast<int>(k.visionAccelerator)) + 0x9e3779b9 + (h << 6) + (h >> 2);
  h ^= std::hash<int>{}(static_cast<int>(k.audioAccelerator)) + 0x9e3779b9 + (h << 6) + (h >> 2);
  return h;
}

// ─── Default EngineCreator ───────────────────────────────────────────────────

static absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> defaultCreator(
    const EngineConfig& cfg) {
  auto create = [&](::litert::lm::Backend backend)
      -> absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> {
    auto assets = ::litert::lm::ModelAssets::Create(cfg.modelPath);
    if (!assets.ok()) return assets.status();

    absl::StatusOr<::litert::lm::EngineSettings> settings;
    if (cfg.enableVision || cfg.enableAudio) {
      settings = ::litert::lm::EngineSettings::CreateDefault(
          std::move(*assets), backend, toBackend(cfg.visionAccelerator),
          toBackend(cfg.audioAccelerator));
    } else {
      settings = ::litert::lm::EngineSettings::CreateDefault(std::move(*assets), backend);
    }
    if (!settings.ok()) return settings.status();
    return ::litert::lm::EngineFactory::CreateDefault(std::move(*settings));
  };

  ::litert::lm::Backend primary = toBackend(cfg.accelerator);
  auto result = create(primary);
  if (result.ok()) return result;

  absl::Status primaryErr = result.status();

  if (cfg.allowFallback && primary != ::litert::lm::Backend::CPU) {
    auto fallback = create(::litert::lm::Backend::CPU);
    if (fallback.ok()) {
      ABSL_LOG(WARNING)
          << "[CortexKernel] Primary backend failed ("
          << primaryErr.message()
          << "); allowFallback=true, retrying with CPU.";
      return fallback;
    }
    return absl::Status(
        primaryErr.code(),
        std::string(primaryErr.message()) +
            " | CPU fallback also failed: " +
            std::string(fallback.status().message()));
  }

  return primaryErr;
}

// ─── LiteRtLmEnginePool ────────────────────────────────────────────────────────

LiteRtLmEnginePool::LiteRtLmEnginePool(LiteRtLmEnginePoolConfig config)
    : config_(config), creator_(defaultCreator) {}

LiteRtLmEnginePool::LiteRtLmEnginePool(LiteRtLmEnginePoolConfig config, EngineCreator creator)
    : config_(config), creator_(std::move(creator)) {}

LiteRtLmEnginePool::~LiteRtLmEnginePool() {
  // Collect all in-flight load futures before tearing down. Detached threads
  // hold `this` and will access mutex_ / entries_ when they complete; we must
  // not destroy the pool while they are still running.
  std::vector<std::shared_future<absl::Status>> pending;
  {
    std::lock_guard<std::mutex> lk(mutex_);
    for (auto& [k, e] : entries_) {
      if (e->state == LiteRtLmEngineState::LOADING && e->loadFuture.valid()) {
        pending.push_back(e->loadFuture);
      }
    }
  }
  for (auto& f : pending) {
    f.wait();
  }
}

int LiteRtLmEnginePool::activeEngineCountLocked() const {
  int count = 0;
  for (const auto& [k, e] : entries_) {
    if (e->state == LiteRtLmEngineState::LOADING || e->state == LiteRtLmEngineState::LOADED ||
        e->state == LiteRtLmEngineState::IDLE) {
      ++count;
    }
  }
  return count;
}

LiteRtLmEngineEntry* LiteRtLmEnginePool::findLruIdleEntryLocked() const {
  LiteRtLmEngineEntry* lru = nullptr;
  for (const auto& [k, e] : entries_) {
    if (e->state == LiteRtLmEngineState::IDLE) {
      if (!lru || e->lastUsed < lru->lastUsed) {
        lru = e.get();
      }
    }
  }
  return lru;
}

void LiteRtLmEnginePool::evictEntryLocked(LiteRtLmEngineEntry* entry) {
  // Caller must hold mutex_, entry->state must be IDLE.
  LiteRtLmEngineKey keyCopy = entry->key;
  entry->state = LiteRtLmEngineState::EVICTING;
  entry->engine.reset();
  entries_.erase(keyCopy);
  // entry is dangling after erase — do not access.
}

void LiteRtLmEnginePool::evictLruIfAtCapacityLocked() {
  if (activeEngineCountLocked() < config_.maxLoadedModels) return;
  LiteRtLmEngineEntry* lru = findLruIdleEntryLocked();
  if (!lru) return;  // all engines in use; caller must handle
  evictEntryLocked(lru);
}

std::shared_future<absl::Status> LiteRtLmEnginePool::startLoadingLocked(
    LiteRtLmEngineEntry* entry) {
  // Caller holds mutex_. Entry state must be set to LOADING before this call.
  std::promise<absl::Status> promise;
  auto shared = promise.get_future().share();
  entry->loadFuture = shared;

  std::thread([this, entry, p = std::move(promise)]() mutable {
    absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> result;
    try {
      result = creator_(entry->config);
    } catch (const std::bad_optional_access&) {
      result = absl::InternalError("engine creation threw bad_optional_access");
    } catch (const std::exception& ex) {
      result = absl::InternalError(std::string("engine creation threw: ") + ex.what());
    }

    absl::Status finalStatus;
    {
      std::lock_guard<std::mutex> lk(mutex_);
      bool cancelled = entry->pendingEviction;
      if (result.ok() && !cancelled) {
        entry->engine = std::move(*result);
        entry->state = LiteRtLmEngineState::IDLE;
        entry->lastUsed = std::chrono::steady_clock::now();
        entry->loadFuture = {};
        finalStatus = absl::OkStatus();
      } else {
        entry->state = LiteRtLmEngineState::UNLOADED;
        entry->engine.reset();
        entry->loadFuture = {};
        LiteRtLmEngineKey keyCopy = entry->key;
        entries_.erase(keyCopy);  // entry is dangling after this
        finalStatus = cancelled ? absl::CancelledError("engine evicted during load")
                                : result.status();
      }
    }
    p.set_value(finalStatus);
  }).detach();

  return shared;
}

absl::StatusOr<LiteRtLmEngineLease> LiteRtLmEnginePool::acquireEngine(
    const LiteRtLmEngineKey& key, const EngineConfig& config) {
  std::shared_future<absl::Status> future;

  {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = entries_.find(key);
    if (it != entries_.end()) {
      LiteRtLmEngineEntry* entry = it->second.get();

      switch (entry->state) {
        case LiteRtLmEngineState::LOADED:
        case LiteRtLmEngineState::IDLE:
          entry->refCount.fetch_add(1, std::memory_order_relaxed);
          entry->state = LiteRtLmEngineState::LOADED;
          entry->lastUsed = std::chrono::steady_clock::now();
          return LiteRtLmEngineLease(entry, this);

        case LiteRtLmEngineState::LOADING:
          future = entry->loadFuture;
          break;

        case LiteRtLmEngineState::EVICTING:
          return absl::UnavailableError("engine is being evicted");

        case LiteRtLmEngineState::UNLOADED:
          // Prior load failed; remove stale entry and reload below.
          entries_.erase(it);
          break;
      }
    }

    if (!future.valid()) {
      // Must load: check capacity first.
      evictLruIfAtCapacityLocked();

      if (activeEngineCountLocked() >= config_.maxLoadedModels) {
        return absl::ResourceExhaustedError(
            "engine pool at capacity, all engines in use");
      }

      auto& entryPtr = entries_[key];
      entryPtr = std::make_unique<LiteRtLmEngineEntry>();
      LiteRtLmEngineEntry* entry = entryPtr.get();
      entry->key = key;
      entry->config = config;
      entry->state = LiteRtLmEngineState::LOADING;

      future = startLoadingLocked(entry);
    }
  }

  // Wait for load outside the lock.
  absl::Status status = future.get();
  if (!status.ok()) return status;

  // Re-acquire lock to increment refCount and transition IDLE → LOADED.
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it == entries_.end()) {
      return absl::UnavailableError("engine entry removed after load");
    }
    LiteRtLmEngineEntry* entry = it->second.get();
    if (entry->state != LiteRtLmEngineState::IDLE && entry->state != LiteRtLmEngineState::LOADED) {
      return absl::UnavailableError("unexpected engine state after load");
    }
    entry->refCount.fetch_add(1, std::memory_order_relaxed);
    entry->state = LiteRtLmEngineState::LOADED;
    entry->lastUsed = std::chrono::steady_clock::now();
    return LiteRtLmEngineLease(entry, this);
  }
}

void LiteRtLmEnginePool::preloadEngine(const LiteRtLmEngineKey& key, const EngineConfig& config) {
  std::lock_guard<std::mutex> lock(mutex_);

  auto it = entries_.find(key);
  if (it != entries_.end()) {
    LiteRtLmEngineState s = it->second->state;
    if (s == LiteRtLmEngineState::LOADING || s == LiteRtLmEngineState::LOADED ||
        s == LiteRtLmEngineState::IDLE) {
      return;  // already loading or loaded
    }
    if (s == LiteRtLmEngineState::UNLOADED) {
      entries_.erase(it);
    }
  }

  evictLruIfAtCapacityLocked();
  if (activeEngineCountLocked() >= config_.maxLoadedModels) return;

  auto& entryPtr = entries_[key];
  entryPtr = std::make_unique<LiteRtLmEngineEntry>();
  LiteRtLmEngineEntry* entry = entryPtr.get();
  entry->key = key;
  entry->config = config;
  entry->state = LiteRtLmEngineState::LOADING;

  startLoadingLocked(entry);
}

void LiteRtLmEnginePool::evictEngine(const LiteRtLmEngineKey& key) {
  std::shared_future<absl::Status> loadFuture;

  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it == entries_.end()) return;
    LiteRtLmEngineEntry* entry = it->second.get();

    switch (entry->state) {
      case LiteRtLmEngineState::IDLE:
        evictEntryLocked(entry);
        return;

      case LiteRtLmEngineState::LOADED:
        // Defer: evict when last lease is released.
        entry->pendingEviction = true;
        return;

      case LiteRtLmEngineState::LOADING:
        // Mark for eviction; loading thread will handle it.
        entry->pendingEviction = true;
        loadFuture = entry->loadFuture;
        break;

      case LiteRtLmEngineState::UNLOADED:
      case LiteRtLmEngineState::EVICTING:
        return;
    }
  }

  // Wait for load to complete if LOADING (cancel not supported in LiteRT-LM 0.10.2).
  if (loadFuture.valid()) {
    loadFuture.get();
    // Loading thread detected pendingEviction and cleaned up.
  }
}

void LiteRtLmEnginePool::evictAllIdle() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<LiteRtLmEngineEntry*> toEvict;
  for (const auto& [k, e] : entries_) {
    if (e->state == LiteRtLmEngineState::IDLE) {
      toEvict.push_back(e.get());
    }
  }
  for (auto* entry : toEvict) {
    evictEntryLocked(entry);
  }
}

void LiteRtLmEnginePool::onMemoryPressure() { evictAllIdle(); }

void LiteRtLmEnginePool::releaseLease(LiteRtLmEngineEntry* entry) {
  // Move the decrement inside the lock so there is no window where refCount==0
  // but state==LOADED outside mutex protection. While a lease exists the entry
  // cannot be evicted (eviction targets only IDLE; state stays LOADED until we
  // transition it here), so entry is guaranteed alive when we enter this call.
  std::lock_guard<std::mutex> lock(mutex_);

  auto it = entries_.find(entry->key);
  if (it == entries_.end() || it->second.get() != entry) return;

  int prev = entry->refCount.fetch_sub(1, std::memory_order_acq_rel);
  if (prev != 1) return;  // other leases remain; stay LOADED

  if (entry->pendingEviction) {
    LiteRtLmEngineKey keyCopy = entry->key;
    entry->engine.reset();
    entries_.erase(keyCopy);
    // entry is dangling after erase
  } else {
    entry->state = LiteRtLmEngineState::IDLE;
    entry->lastUsed = std::chrono::steady_clock::now();
  }
}

LiteRtLmEngineState LiteRtLmEnginePool::engineState(const LiteRtLmEngineKey& key) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return LiteRtLmEngineState::UNLOADED;
  return it->second->state;
}

int LiteRtLmEnginePool::engineRefCount(const LiteRtLmEngineKey& key) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return 0;
  return it->second->refCount.load(std::memory_order_relaxed);
}

std::vector<LiteRtLmEngineKey> LiteRtLmEnginePool::loadedEngineKeys() const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<LiteRtLmEngineKey> keys;
  for (const auto& [k, e] : entries_) {
    if (e->state == LiteRtLmEngineState::LOADED || e->state == LiteRtLmEngineState::IDLE) {
      keys.push_back(k);
    }
  }
  return keys;
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
