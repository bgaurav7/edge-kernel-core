#pragma once

#ifdef CK_WITH_LITERTLM

#include <memory>
#include <utility>

#include "LiteRtLmEnginePool.h"
#include "absl/status/statusor.h"
#include "runtime/engine/engine.h"

namespace cortexkernel::litertlm::testutil {

inline EngineCreationResult requestedTierResult(
    std::unique_ptr<::litert::lm::Engine> engine,
    const EngineConfig& cfg) {
  return EngineCreationResult{
      std::move(engine),
      EngineRuntimeFacts{EngineCreationTier::REQUESTED, cfg.enableVision,
                         cfg.enableAudio, ModalitiesProbed{},
                         ModelCapabilities{}, ::litert::lm::Backend::CPU,
                         false}};
}

template <typename Factory>
LiteRtLmEnginePool::EngineCreator wrapEngineFactory(Factory factory) {
  return [factory = std::move(factory)](
             const EngineConfig& cfg) -> absl::StatusOr<EngineCreationResult> {
    auto engine = factory(cfg);
    if (!engine.ok()) return engine.status();
    return requestedTierResult(std::move(*engine), cfg);
  };
}

}  // namespace cortexkernel::litertlm::testutil

#endif  // CK_WITH_LITERTLM
