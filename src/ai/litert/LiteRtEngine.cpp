#include "LiteRtEngine.h"

#ifdef CORTEX_WITH_LITERT_LM
#include "LiteRtUtils.h"

#include <stdexcept>
#include <string>

namespace cortexkernel::litert {

LiteRtEngine::LiteRtEngine(const EngineConfig& config) : config_(config) {
  auto assets = litert::lm::ModelAssets::Create(config.modelPath);
  if (!assets.ok()) {
    throw std::runtime_error("ModelAssets::Create failed: " +
                             std::string(assets.status().message()));
  }

  std::unique_ptr<litert::lm::EngineSettings> settings;
  if (config.enableVision || config.enableAudio) {
    auto s = litert::lm::EngineSettings::CreateDefault(
        **assets, toBackend(config.accelerator), toBackend(config.visionAccelerator),
        toBackend(config.audioAccelerator));
    if (!s.ok()) {
      throw std::runtime_error("EngineSettings failed: " +
                               std::string(s.status().message()));
    }
    settings = std::move(*s);
  } else {
    auto s = litert::lm::EngineSettings::CreateDefault(**assets, toBackend(config.accelerator));
    if (!s.ok()) {
      throw std::runtime_error("EngineSettings failed: " +
                               std::string(s.status().message()));
    }
    settings = std::move(*s);
  }

  auto engine = litert::lm::Engine::CreateEngine(*settings);
  if (!engine.ok()) {
    throw std::runtime_error("Engine::CreateEngine failed: " +
                             std::string(engine.status().message()));
  }
  engine_ = std::move(*engine);
}

litert::lm::Engine& LiteRtEngine::engine() { return *engine_; }

}  // namespace cortexkernel::litert
#endif
