#include "LiteRtLmEngine.h"

#ifdef LITEKERNEL_WITH_LITERTLM
#include "absl/log/log.h"

namespace litekernel::litertlm {

LiteRtLmEngine::LiteRtLmEngine(const EngineConfig& config,
                               std::unique_ptr<::litert::lm::Engine> engine,
                               ModelCapabilities model_capabilities,
                               bool vision_available, bool audio_available,
                               EngineCreationTier tier)
    : config_(config),
      engine_(std::move(engine)),
      model_capabilities_(std::move(model_capabilities)),
      vision_available_(vision_available),
      audio_available_(audio_available),
      tier_(tier) {}

LiteRtLmEngine::~LiteRtLmEngine() = default;

}  // namespace litekernel::litertlm
#endif
