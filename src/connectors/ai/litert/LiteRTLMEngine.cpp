#include "LiteRTLMEngine.h"

#include <stdexcept>
#include <utility>

#if CORTEXKERNEL_HAVE_LITERT_LM
#include "runtime/engine/engine_factory.h"
#include "runtime/engine/engine_settings.h"
#include "runtime/executor/executor_settings_base.h"
#endif

namespace cortexkernel::litert {

#if CORTEXKERNEL_HAVE_LITERT_LM

namespace {

::litert::lm::Backend ToBackend(LiteRTAcceleratorTag a) {
  using ::litert::lm::Backend;
  switch (a) {
    case LiteRTAcceleratorTag::CPU:
      return Backend::CPU;
    case LiteRTAcceleratorTag::GPU:
      return Backend::GPU;
    case LiteRTAcceleratorTag::NPU:
      return Backend::NPU;
    case LiteRTAcceleratorTag::AUTO:
      return Backend::CPU;
  }
  return Backend::CPU;
}

}  // namespace

#endif

LiteRTLMEngine::LiteRTLMEngine(const EngineConfigLite& config)
    : config_(config) {
#if CORTEXKERNEL_HAVE_LITERT_LM
  auto assets = ::litert::lm::ModelAssets::Create(config_.model_path);
  if (!assets.ok()) {
    throw std::runtime_error("ModelAssets::Create failed: " +
                             std::string(assets.status().message()));
  }

  std::optional<::litert::lm::Backend> vision;
  std::optional<::litert::lm::Backend> audio;
  if (config_.enable_vision) {
    vision = ToBackend(config_.vision_accelerator);
  }
  if (config_.enable_audio) {
    audio = ToBackend(config_.audio_accelerator);
  }

  auto settings = ::litert::lm::EngineSettings::CreateDefault(
      std::move(*assets), ToBackend(config_.accelerator), vision, audio);
  if (!settings.ok()) {
    throw std::runtime_error("EngineSettings::CreateDefault failed: " +
                             std::string(settings.status().message()));
  }

  auto engine = ::litert::lm::EngineFactory::CreateAny(std::move(*settings));
  if (!engine.ok()) {
    throw std::runtime_error("EngineFactory::CreateAny failed: " +
                             std::string(engine.status().message()));
  }
  engine_ = std::move(*engine);
#else
  (void)config_;
#endif
}

}  // namespace cortexkernel::litert
