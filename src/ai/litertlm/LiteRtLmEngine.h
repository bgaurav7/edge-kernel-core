#pragma once

#include "LiteRtLmEngineConfig.h"
#include "LiteRtLmModelCapabilities.h"

#ifdef CK_WITH_LITERTLM
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include "absl/status/statusor.h"
#include "runtime/engine/engine.h"

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;

/**
 * LiteRtLmEngine: Core inference engine resource for LiteRT-LM.
 * Wrapped by LiteRtLmBackendModel and managed by RuntimeModelPool.
 */
class LiteRtLmEngine {
 public:
  // Constructor for pre-created vendor engine (used by adapter).
  LiteRtLmEngine(const EngineConfig& config,
                 std::unique_ptr<::litert::lm::Engine> engine,
                 ModelCapabilities model_capabilities,
                 bool vision_available, bool audio_available,
                 EngineCreationTier tier);

  ~LiteRtLmEngine();

  // Non-copyable
  LiteRtLmEngine(const LiteRtLmEngine&) = delete;
  LiteRtLmEngine& operator=(const LiteRtLmEngine&) = delete;

  // Access to internal vendor engine
  ::litert::lm::Engine& vendorEngine() { return *engine_; }

  // Wrappers for vendor engine
  absl::StatusOr<std::unique_ptr<::litert::lm::Engine::Session>> CreateSession(
      const ::litert::lm::SessionConfig& config) {
    return engine_->CreateSession(config);
  }

  absl::Status WaitUntilDone(absl::Duration timeout) {
    return engine_->WaitUntilDone(timeout);
  }

  const EngineConfig& config() const { return config_; }

  // Modality availability (post-initialization)
  bool visionAvailable() const { return vision_available_; }
  bool audioAvailable() const { return audio_available_; }

  // Creation tier used (REQUESTED / CPU / TEXT_ONLY, etc.)
  EngineCreationTier creationTier() const { return tier_; }

  const ModelCapabilities& modelCapabilities() const { return model_capabilities_; }

 private:
  const EngineConfig config_;
  std::unique_ptr<::litert::lm::Engine> engine_;
  ModelCapabilities model_capabilities_;

  bool vision_available_ = false;
  bool audio_available_ = false;
  EngineCreationTier tier_ = EngineCreationTier::REQUESTED;
};

}  // namespace cortexkernel::litertlm
#endif
