#include "LiteRtLmEngine.h"

#ifdef LITEKERNEL_WITH_LITERTLM

namespace litekernel::litertlm {

LiteRtLmEngine::LiteRtLmEngine(const EngineConfig& config)
    : config_(config),
      pool_(std::make_shared<LiteRtLmEnginePool>([] {
        LiteRtLmEnginePoolConfig cfg;
        cfg.maxLoadedModels = 1;
        return cfg;
      }())),
      key_(LiteRtLmEngineKey::fromConfig(config, pool_->healthState())) {}

LiteRtLmEngine::LiteRtLmEngine(const EngineConfig& config,
                               std::shared_ptr<LiteRtLmEnginePool> pool)
    : config_(config),
      pool_(std::move(pool)),
      key_(LiteRtLmEngineKey::fromConfig(config, pool_->healthState())) {}

absl::StatusOr<LiteRtLmEngineLease> LiteRtLmEngine::acquireLease() {
  return pool_->acquireEngine(key_, config_);
}

void LiteRtLmEngine::preload() { pool_->preloadEngine(key_, config_); }

absl::StatusOr<std::pair<bool, bool>> LiteRtLmEngine::ensureLoadedModalities() {
  auto r = pool_->acquireEngine(key_, config_);
  if (!r.ok()) return r.status();
  // Lease held: entry is LOADED and cannot be evicted — read flags atomically.
  bool v = pool_->visionAvailable(key_, config_.enableVision);
  bool a = pool_->audioAvailable(key_, config_.enableAudio);
  return std::make_pair(v, a);
  // Lease released here; entry returns to IDLE.
}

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

ModalitiesProbed LiteRtLmEngine::modalitiesProbed() const {
  return pool_->modalitiesProbed(key_);
}

ModelCapabilities LiteRtLmEngine::modelCapabilities() const {
  return pool_->modelCapabilities(key_);
}

}  // namespace litekernel::litertlm

#endif  // LITEKERNEL_WITH_LITERTLM
