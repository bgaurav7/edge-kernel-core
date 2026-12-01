#pragma once

#include "LiteRtLmEngineConfig.h"

#ifdef LITEKERNEL_WITH_LITERTLM
#include <memory>

#include "LiteRtLmEngineLease.h"
#include "LiteRtLmEnginePool.h"
#include "LiteRtLmModelCapabilities.h"
#include "absl/status/statusor.h"
#endif

namespace litekernel::litertlm {

#ifdef LITEKERNEL_WITH_LITERTLM
// Thin wrapper around LiteRtLmEnginePool. Holds a key derived from EngineConfig
// and delegates all lifecycle management to the pool.
//
// Multiple LiteRtLmEngine instances may share one LiteRtLmEnginePool (same model,
// different callers). When each caller constructs its own LiteRtLmEngine with the
// default constructor, each gets a private pool of maxLoadedModels=1.
class LiteRtLmEngine {
 public:
  // Default: private pool with capacity 1.
  explicit LiteRtLmEngine(const EngineConfig& config);

  LiteRtLmEngine(const LiteRtLmEngine&) = delete;
  LiteRtLmEngine& operator=(const LiteRtLmEngine&) = delete;

  // Shared pool: use when multiple callers should compete for the same capacity.
  LiteRtLmEngine(const EngineConfig& config, std::shared_ptr<LiteRtLmEnginePool> pool);

  // Acquire a lease for inference. Loads the engine on first call; blocks if
  // currently loading; returns error if pool exhausted or load fails.
  absl::StatusOr<LiteRtLmEngineLease> acquireLease();

  // Hint: start loading in the background without waiting.
  void preload();

  // Block until the engine is loaded, then atomically read and return
  // {visionAvailable, audioAvailable} while the lease is still held.
  // Safer than ensureLoaded() + separate visionAvailable() calls: reading the
  // flags while the lease is held prevents a TOCTOU where a concurrent eviction
  // could make the entry disappear between the load-complete and the query.
  absl::StatusOr<std::pair<bool, bool>> ensureLoadedModalities();

  // Pool access for monitoring and testing.
  LiteRtLmEnginePool& pool();

  const EngineConfig& config() const { return config_; }

  // Returns which fallback tier was used during engine creation.
  // Returns REQUESTED when the engine is not yet loaded.
  EngineCreationTier creationTier() const;

  // Returns whether vision is actually available after fallback.
  // Before the engine loads, returns the configured intent (enableVision).
  bool visionAvailable() const;

  // Returns whether audio is actually available after fallback.
  // Before the engine loads, returns the configured intent (enableAudio).
  bool audioAvailable() const;

  // Returns which modality executors were validated by a live probe during creation.
  // Returns zeroed struct before the engine loads or for text-only engines.
  ModalitiesProbed modalitiesProbed() const;

  // Returns static model capabilities detected from the model file.
  // Returns a zeroed struct before the engine loads.
  ModelCapabilities modelCapabilities() const;

 private:
  EngineConfig config_;
  std::shared_ptr<LiteRtLmEnginePool> pool_;  // constructed before key_: pool ctor runs arch check
  LiteRtLmEngineKey key_;
};
#endif

}  // namespace litekernel::litertlm
