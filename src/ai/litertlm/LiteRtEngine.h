#pragma once

#include "LiteRtEngineConfig.h"

#ifdef CK_WITH_LITERTLM
#include "LiteRtEnginePool.h"
#include "LiteRtEngineLease.h"
#include "absl/status/statusor.h"
#include <memory>
#endif

namespace cortexkernel::litertlm {

#ifdef CK_WITH_LITERTLM
// Thin wrapper around LiteRtEnginePool. Holds a key derived from EngineConfig
// and delegates all lifecycle management to the pool.
//
// Multiple LiteRtEngine instances may share one LiteRtEnginePool (same model,
// different callers). When each caller constructs its own LiteRtEngine with the
// default constructor, each gets a private pool of maxLoadedModels=1.
class LiteRtEngine {
 public:
  // Default: private pool with capacity 1.
  explicit LiteRtEngine(const EngineConfig& config);

  LiteRtEngine(const LiteRtEngine&) = delete;
  LiteRtEngine& operator=(const LiteRtEngine&) = delete;

  // Shared pool: use when multiple callers should compete for the same capacity.
  LiteRtEngine(const EngineConfig& config, std::shared_ptr<LiteRtEnginePool> pool);

  // Acquire a lease for inference. Loads the engine on first call; blocks if
  // currently loading; returns error if pool exhausted or load fails.
  absl::StatusOr<LiteRtEngineLease> acquireLease();

  // Hint: start loading in the background without waiting.
  void preload();

  // Pool access for monitoring and testing.
  LiteRtEnginePool& pool();

  const EngineConfig& config() const { return config_; }

 private:
  EngineConfig config_;
  LiteRtEngineKey key_;
  std::shared_ptr<LiteRtEnginePool> pool_;
};
#endif

}  // namespace cortexkernel::litertlm
