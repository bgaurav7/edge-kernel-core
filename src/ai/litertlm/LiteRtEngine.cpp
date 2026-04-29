#include "LiteRtEngine.h"

#ifdef CK_WITH_LITERTLM

namespace cortexkernel::litertlm {

LiteRtEngine::LiteRtEngine(const EngineConfig& config)
    : config_(config),
      key_(LiteRtEngineKey::fromConfig(config)),
      pool_(std::make_shared<LiteRtEnginePool>(LiteRtEnginePoolConfig{.maxLoadedModels = 1})) {}

LiteRtEngine::LiteRtEngine(const EngineConfig& config, std::shared_ptr<LiteRtEnginePool> pool)
    : config_(config), key_(LiteRtEngineKey::fromConfig(config)), pool_(std::move(pool)) {}

absl::StatusOr<LiteRtEngineLease> LiteRtEngine::acquireLease() {
  return pool_->acquireEngine(key_, config_);
}

void LiteRtEngine::preload() { pool_->preloadEngine(key_, config_); }

LiteRtEnginePool& LiteRtEngine::pool() { return *pool_; }

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
