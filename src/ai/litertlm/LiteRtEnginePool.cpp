#include "LiteRtEnginePool.h"

#ifdef CK_WITH_LITERTLM
#include "LiteRtUtils.h"

#include "runtime/engine/engine_factory.h"
#include "runtime/engine/engine_settings.h"

#include <cassert>
#include <stdexcept>
#include <thread>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace cortexkernel::litertlm {

// ─── LiteRtEngineKey ────────────────────────────────────────────────────────

bool LiteRtEngineKey::operator==(const LiteRtEngineKey& o) const noexcept {
  return modelPath == o.modelPath && accelerator == o.accelerator &&
         enableVision == o.enableVision && enableAudio == o.enableAudio;
}

LiteRtEngineKey LiteRtEngineKey::fromConfig(const EngineConfig& config) {
  return {config.modelPath, config.accelerator, config.enableVision, config.enableAudio};
}

std::size_t LiteRtEngineKeyHash::operator()(const LiteRtEngineKey& k) const noexcept {
  std::size_t h = std::hash<std::string>{}(k.modelPath);
  h ^= std::hash<int>{}(static_cast<int>(k.accelerator)) + 0x9e3779b9 + (h << 6) + (h >> 2);
  h ^= std::hash<bool>{}(k.enableVision) + 0x9e3779b9 + (h << 6) + (h >> 2);
  h ^= std::hash<bool>{}(k.enableAudio) + 0x9e3779b9 + (h << 6) + (h >> 2);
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
#if defined(__APPLE__) && TARGET_OS_OSX
    auto fallback = create(::litert::lm::Backend::CPU);
    if (fallback.ok()) return fallback;
    return absl::Status(primaryErr.code(),
                        std::string(primaryErr.message()) + " | CPU fallback: " +
                            std::string(fallback.status().message()));
#endif
  }

  return primaryErr;
}

// ─── LiteRtEnginePool ────────────────────────────────────────────────────────

LiteRtEnginePool::LiteRtEnginePool(LiteRtEnginePoolConfig config)
    : config_(config), creator_(defaultCreator) {}

LiteRtEnginePool::LiteRtEnginePool(LiteRtEnginePoolConfig config, EngineCreator creator)
    : config_(config), creator_(std::move(creator)) {}

LiteRtEnginePool::~LiteRtEnginePool() {
  // Collect all in-flight load futures before tearing down. Detached threads
  // hold `this` and will access mutex_ / entries_ when they complete; we must
  // not destroy the pool while they are still running.
  std::vector<std::shared_future<absl::Status>> pending;
  {
    std::lock_guard<std::mutex> lk(mutex_);
    for (auto& [k, e] : entries_) {
      if (e->state == LiteRtEngineState::LOADING && e->loadFuture.valid()) {
        pending.push_back(e->loadFuture);
      }
    }
  }
  for (auto& f : pending) {
    f.wait();
  }
}

int LiteRtEnginePool::activeEngineCountLocked() const {
  int count = 0;
  for (const auto& [k, e] : entries_) {
    if (e->state == LiteRtEngineState::LOADING || e->state == LiteRtEngineState::LOADED ||
        e->state == LiteRtEngineState::IDLE) {
      ++count;
    }
  }
  return count;
}

LiteRtEngineEntry* LiteRtEnginePool::findLruIdleEntryLocked() const {
  LiteRtEngineEntry* lru = nullptr;
  for (const auto& [k, e] : entries_) {
    if (e->state == LiteRtEngineState::IDLE) {
      if (!lru || e->lastUsed < lru->lastUsed) {
        lru = e.get();
      }
    }
  }
  return lru;
}

void LiteRtEnginePool::evictEntryLocked(LiteRtEngineEntry* entry) {
  // Caller must hold mutex_, entry->state must be IDLE.
  LiteRtEngineKey keyCopy = entry->key;
  entry->state = LiteRtEngineState::EVICTING;
  entry->engine.reset();
  entries_.erase(keyCopy);
  // entry is dangling after erase — do not access.
}

void LiteRtEnginePool::evictLruIfAtCapacityLocked() {
  if (activeEngineCountLocked() < config_.maxLoadedModels) return;
  LiteRtEngineEntry* lru = findLruIdleEntryLocked();
  if (!lru) return;  // all engines in use; caller must handle
  evictEntryLocked(lru);
}

std::shared_future<absl::Status> LiteRtEnginePool::startLoadingLocked(
    LiteRtEngineEntry* entry) {
  // Caller holds mutex_. Entry state must be set to LOADING before this call.
  std::promise<absl::Status> promise;
  auto shared = promise.get_future().share();
  entry->loadFuture = shared;

  std::thread([this, entry, p = std::move(promise)]() mutable {
    absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> result = creator_(entry->config);

    absl::Status finalStatus;
    {
      std::lock_guard<std::mutex> lk(mutex_);
      bool cancelled = entry->pendingEviction;
      if (result.ok() && !cancelled) {
        entry->engine = std::move(*result);
        entry->state = LiteRtEngineState::IDLE;
        entry->lastUsed = std::chrono::steady_clock::now();
        entry->loadFuture = {};
        finalStatus = absl::OkStatus();
      } else {
        entry->state = LiteRtEngineState::UNLOADED;
        entry->engine.reset();
        entry->loadFuture = {};
        LiteRtEngineKey keyCopy = entry->key;
        entries_.erase(keyCopy);  // entry is dangling after this
        finalStatus = cancelled ? absl::CancelledError("engine evicted during load")
                                : result.status();
      }
    }
    p.set_value(finalStatus);
  }).detach();

  return shared;
}

absl::StatusOr<LiteRtEngineLease> LiteRtEnginePool::acquireEngine(
    const LiteRtEngineKey& key, const EngineConfig& config) {
  std::shared_future<absl::Status> future;

  {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = entries_.find(key);
    if (it != entries_.end()) {
      LiteRtEngineEntry* entry = it->second.get();

      switch (entry->state) {
        case LiteRtEngineState::LOADED:
        case LiteRtEngineState::IDLE:
          entry->refCount.fetch_add(1, std::memory_order_relaxed);
          entry->state = LiteRtEngineState::LOADED;
          entry->lastUsed = std::chrono::steady_clock::now();
          return LiteRtEngineLease(entry, this);

        case LiteRtEngineState::LOADING:
          future = entry->loadFuture;
          break;

        case LiteRtEngineState::EVICTING:
          return absl::UnavailableError("engine is being evicted");

        case LiteRtEngineState::UNLOADED:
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
      entryPtr = std::make_unique<LiteRtEngineEntry>();
      LiteRtEngineEntry* entry = entryPtr.get();
      entry->key = key;
      entry->config = config;
      entry->state = LiteRtEngineState::LOADING;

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
    LiteRtEngineEntry* entry = it->second.get();
    if (entry->state != LiteRtEngineState::IDLE && entry->state != LiteRtEngineState::LOADED) {
      return absl::UnavailableError("unexpected engine state after load");
    }
    entry->refCount.fetch_add(1, std::memory_order_relaxed);
    entry->state = LiteRtEngineState::LOADED;
    entry->lastUsed = std::chrono::steady_clock::now();
    return LiteRtEngineLease(entry, this);
  }
}

void LiteRtEnginePool::preloadEngine(const LiteRtEngineKey& key, const EngineConfig& config) {
  std::lock_guard<std::mutex> lock(mutex_);

  auto it = entries_.find(key);
  if (it != entries_.end()) {
    LiteRtEngineState s = it->second->state;
    if (s == LiteRtEngineState::LOADING || s == LiteRtEngineState::LOADED ||
        s == LiteRtEngineState::IDLE) {
      return;  // already loading or loaded
    }
    if (s == LiteRtEngineState::UNLOADED) {
      entries_.erase(it);
    }
  }

  evictLruIfAtCapacityLocked();
  if (activeEngineCountLocked() >= config_.maxLoadedModels) return;

  auto& entryPtr = entries_[key];
  entryPtr = std::make_unique<LiteRtEngineEntry>();
  LiteRtEngineEntry* entry = entryPtr.get();
  entry->key = key;
  entry->config = config;
  entry->state = LiteRtEngineState::LOADING;

  startLoadingLocked(entry);
}

void LiteRtEnginePool::evictEngine(const LiteRtEngineKey& key) {
  std::shared_future<absl::Status> loadFuture;

  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it == entries_.end()) return;
    LiteRtEngineEntry* entry = it->second.get();

    switch (entry->state) {
      case LiteRtEngineState::IDLE:
        evictEntryLocked(entry);
        return;

      case LiteRtEngineState::LOADED:
        // Defer: evict when last lease is released.
        entry->pendingEviction = true;
        return;

      case LiteRtEngineState::LOADING:
        // Mark for eviction; loading thread will handle it.
        entry->pendingEviction = true;
        loadFuture = entry->loadFuture;
        break;

      case LiteRtEngineState::UNLOADED:
      case LiteRtEngineState::EVICTING:
        return;
    }
  }

  // Wait for load to complete if LOADING (cancel not supported in LiteRT-LM 0.10.2).
  if (loadFuture.valid()) {
    loadFuture.get();
    // Loading thread detected pendingEviction and cleaned up.
  }
}

void LiteRtEnginePool::evictAllIdle() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<LiteRtEngineEntry*> toEvict;
  for (const auto& [k, e] : entries_) {
    if (e->state == LiteRtEngineState::IDLE) {
      toEvict.push_back(e.get());
    }
  }
  for (auto* entry : toEvict) {
    evictEntryLocked(entry);
  }
}

void LiteRtEnginePool::onMemoryPressure() { evictAllIdle(); }

void LiteRtEnginePool::releaseLease(LiteRtEngineEntry* entry) {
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
    LiteRtEngineKey keyCopy = entry->key;
    entry->engine.reset();
    entries_.erase(keyCopy);
    // entry is dangling after erase
  } else {
    entry->state = LiteRtEngineState::IDLE;
    entry->lastUsed = std::chrono::steady_clock::now();
  }
}

LiteRtEngineState LiteRtEnginePool::engineState(const LiteRtEngineKey& key) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return LiteRtEngineState::UNLOADED;
  return it->second->state;
}

int LiteRtEnginePool::engineRefCount(const LiteRtEngineKey& key) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return 0;
  return it->second->refCount.load(std::memory_order_relaxed);
}

std::vector<LiteRtEngineKey> LiteRtEnginePool::loadedEngineKeys() const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<LiteRtEngineKey> keys;
  for (const auto& [k, e] : entries_) {
    if (e->state == LiteRtEngineState::LOADED || e->state == LiteRtEngineState::IDLE) {
      keys.push_back(k);
    }
  }
  return keys;
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
