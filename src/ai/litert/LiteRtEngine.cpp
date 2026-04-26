#include "LiteRtEngine.h"

#ifdef CK_WITH_LITERT
#include "LiteRtUtils.h"

#include "runtime/engine/engine_factory.h"

#include "absl/status/statusor.h"

#include <stdexcept>
#include <string>

namespace cortexkernel::litert {

LiteRtEngine::LiteRtEngine(const EngineConfig& config) : config_(config) {
  auto assets = ::litert::lm::ModelAssets::Create(config.modelPath);
  if (!assets.ok()) {
    throw std::runtime_error("ModelAssets::Create failed: " +
                             std::string(assets.status().message()));
  }

  absl::StatusOr<::litert::lm::EngineSettings> settings;
  if (config.enableVision || config.enableAudio) {
    settings = ::litert::lm::EngineSettings::CreateDefault(
        std::move(*assets), toBackend(config.accelerator),
        toBackend(config.visionAccelerator), toBackend(config.audioAccelerator));
  } else {
    settings =
        ::litert::lm::EngineSettings::CreateDefault(std::move(*assets), toBackend(config.accelerator));
  }
  if (!settings.ok()) {
    throw std::runtime_error("EngineSettings::CreateDefault failed: " +
                             std::string(settings.status().message()));
  }

  auto engine = ::litert::lm::EngineFactory::CreateDefault(std::move(*settings));
  if (!engine.ok()) {
    throw std::runtime_error("EngineFactory::CreateDefault failed: " +
                             std::string(engine.status().message()));
  }
  engine_ = std::move(*engine);
}

::litert::lm::Engine& LiteRtEngine::engine() { return *engine_; }

}  // namespace cortexkernel::litert
#endif
