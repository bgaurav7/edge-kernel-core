#include "LiteRtEngine.h"

#ifdef CK_WITH_LITERT
#include "LiteRtUtils.h"

#include "runtime/engine/engine_factory.h"

#include "absl/status/statusor.h"

#include <stdexcept>
#include <string>
#include <vector>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace cortexkernel::litertlm {

LiteRtEngine::LiteRtEngine(const EngineConfig& config) : config_(config) {
  auto create_engine_for_backend = [&](::litert::lm::Backend backend)
      -> absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> {
    // EngineSettings::CreateDefault takes ownership of ModelAssets, so each
    // retry path recreates assets from the model path.
    auto retry_assets = ::litert::lm::ModelAssets::Create(config.modelPath);
    if (!retry_assets.ok()) {
      return retry_assets.status();
    }

    absl::StatusOr<::litert::lm::EngineSettings> settings;
    if (config.enableVision || config.enableAudio) {
      settings = ::litert::lm::EngineSettings::CreateDefault(
          std::move(*retry_assets), backend, toBackend(config.visionAccelerator),
          toBackend(config.audioAccelerator));
    } else {
      settings =
          ::litert::lm::EngineSettings::CreateDefault(std::move(*retry_assets), backend);
    }
    if (!settings.ok()) {
      return settings.status();
    }
    return ::litert::lm::EngineFactory::CreateDefault(std::move(*settings));
  };

  const bool is_auto =
      config.accelerator ==
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator::AUTO;

  std::vector<::litert::lm::Backend> backend_attempts;
  if (is_auto) {
    // AUTO policy: prefer fastest accelerators first and gracefully fall back.
    backend_attempts = {::litert::lm::Backend::GPU, ::litert::lm::Backend::NPU,
                        ::litert::lm::Backend::CPU};
  } else {
    backend_attempts = {toBackend(config.accelerator)};
  }

  absl::Status last_error = absl::UnknownError("No backend attempt made.");
  for (const auto backend : backend_attempts) {
    auto engine = create_engine_for_backend(backend);
    if (engine.ok()) {
      engine_ = std::move(*engine);
      using_gpu_backend_ = backend == ::litert::lm::Backend::GPU;
      return;
    }
    last_error = engine.status();
    if (!is_auto) {
#if defined(__APPLE__) && !TARGET_OS_IPHONE
      const bool gpu_requested = backend == ::litert::lm::Backend::GPU;
      if (gpu_requested && config.allowFallback) {
        auto cpu_engine = create_engine_for_backend(::litert::lm::Backend::CPU);
        if (cpu_engine.ok()) {
          engine_ = std::move(*cpu_engine);
          using_gpu_backend_ = false;
          return;
        }
        throw std::runtime_error(
            "EngineFactory::CreateDefault failed for GPU and CPU fallback: " +
            std::string(last_error.message()) + " | " +
            std::string(cpu_engine.status().message()));
      }
#endif
      break;
    }
  }

  throw std::runtime_error("EngineFactory::CreateDefault failed: " +
                           std::string(last_error.message()));
}

::litert::lm::Engine& LiteRtEngine::engine() { return *engine_; }

}  // namespace cortexkernel::litertlm
#endif
