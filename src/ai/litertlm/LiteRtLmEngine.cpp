#include "LiteRtLmEngine.h"

#ifdef CK_WITH_LITERTLM

namespace cortexkernel::litertlm {

LiteRtLmEngine::LiteRtLmEngine(const EngineConfig& config)
    : config_(config),
      key_(LiteRtLmEngineKey::fromConfig(config)),
      pool_(std::make_shared<LiteRtLmEnginePool>([] {
        LiteRtLmEnginePoolConfig cfg;
        cfg.maxLoadedModels = 1;
        return cfg;
      }())) {}

LiteRtLmEngine::LiteRtLmEngine(const EngineConfig& config, std::shared_ptr<LiteRtLmEnginePool> pool)
    : config_(config), key_(LiteRtLmEngineKey::fromConfig(config)), pool_(std::move(pool)) {}

absl::StatusOr<LiteRtLmEngineLease> LiteRtLmEngine::acquireLease() {
  return pool_->acquireEngine(key_, config_);
}

void LiteRtLmEngine::preload() { pool_->preloadEngine(key_, config_); }

LiteRtLmEnginePool& LiteRtLmEngine::pool() { return *pool_; }

EngineCreationTier LiteRtLmEngine::creationTier() const {
  return pool_->creationTier(key_);
}

bool LiteRtLmEngine::visionAvailable() const {
  return pool_->visionAvailable(key_, config_.enableVision);
}

bool LiteRtLmEngine::audioAvailable() const {
  return pool_->audioAvailable(key_, config_.enableAudio);
}

bool LiteRtLmEngine::probeActuallyRan() const {
  return pool_->probeActuallyRan(key_);
}

ModelCapabilities LiteRtLmEngine::modelCapabilities() const {
  return pool_->modelCapabilities(key_);
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
