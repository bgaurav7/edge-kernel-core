#include "LiteRtLmBackendResolver.h"

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmUtils.h"

#include "absl/log/log.h"
#include "runtime/engine/engine_settings.h"

namespace cortexkernel::litertlm {

// ─── detectModelCapabilities ─────────────────────────────────────────────────
//
// Uses EngineSettings::CreateDefault (settings construction only — no engine
// loading) to determine which sections exist in the model file.
//
// Detection strategy: probe from most to least capable.
//   Pass 1: text=CPU, vision=GPU, audio=CPU  → detect both modalities
//   Pass 2: text=CPU, vision=GPU             → detect vision only
//   Pass 3: text=CPU, audio=CPU              → detect audio only
//   Pass 4: text=CPU only                    → at minimum detect context window
//
// GetVisionExecutorSettings().has_value() is true only when CreateDefault
// actually found and parsed a vision section in the model file.
// If CreateDefault returns an error for a given pass, the modality is absent.
// GPU is used for vision detection because it matches the typical production
// path; the result (has_value) is the same regardless of requested backend.

ModelCapabilities detectModelCapabilities(const std::string& modelPath) {
  ModelCapabilities caps;

  auto readMeta = [&caps](const ::litert::lm::EngineSettings& s) {
    if (caps.contextWindowTokens == 0) {
      const auto& meta = s.GetLlmMetadata();
      if (meta.has_value() && meta->max_num_tokens() > 0) {
        caps.contextWindowTokens = static_cast<int>(meta->max_num_tokens());
      }
    }
  };

  // Pass 1: vision + audio.
  {
    auto assets = ::litert::lm::ModelAssets::Create(modelPath);
    if (!assets.ok()) {
      ABSL_LOG(WARNING) << "[CortexKernel] detectModelCapabilities: cannot open model file: "
                        << assets.status().message();
      return caps;
    }
    auto s = ::litert::lm::EngineSettings::CreateDefault(
        std::move(*assets), ::litert::lm::Backend::CPU,
        std::optional<::litert::lm::Backend>{::litert::lm::Backend::GPU},
        std::optional<::litert::lm::Backend>{::litert::lm::Backend::CPU});
    if (s.ok()) {
      caps.hasVision = s->GetVisionExecutorSettings().has_value();
      caps.hasAudio = s->GetAudioExecutorSettings().has_value();
      readMeta(*s);
      if (caps.hasVision || caps.hasAudio) return caps;
      // Neither executor was found — continue to more targeted passes.
    }
  }

  // Pass 2: vision only (model may not have audio).
  {
    auto assets = ::litert::lm::ModelAssets::Create(modelPath);
    if (assets.ok()) {
      auto s = ::litert::lm::EngineSettings::CreateDefault(
          std::move(*assets), ::litert::lm::Backend::CPU,
          std::optional<::litert::lm::Backend>{::litert::lm::Backend::GPU},
          std::nullopt);
      if (s.ok()) {
        caps.hasVision = s->GetVisionExecutorSettings().has_value();
        readMeta(*s);
        if (caps.hasVision) return caps;
      }
    }
  }

  // Pass 3: audio only.
  {
    auto assets = ::litert::lm::ModelAssets::Create(modelPath);
    if (assets.ok()) {
      auto s = ::litert::lm::EngineSettings::CreateDefault(
          std::move(*assets), ::litert::lm::Backend::CPU, std::nullopt,
          std::optional<::litert::lm::Backend>{::litert::lm::Backend::CPU});
      if (s.ok()) {
        caps.hasAudio = s->GetAudioExecutorSettings().has_value();
        readMeta(*s);
        if (caps.hasAudio) return caps;
      }
    }
  }

  // Pass 4: text only — at least read context-window metadata.
  {
    auto assets = ::litert::lm::ModelAssets::Create(modelPath);
    if (assets.ok()) {
      auto s = ::litert::lm::EngineSettings::CreateDefault(std::move(*assets),
                                                           ::litert::lm::Backend::CPU);
      if (s.ok()) readMeta(*s);
    }
  }

  return caps;
}

// ─── resolveBackends ─────────────────────────────────────────────────────────

ResolvedBackends resolveBackends(const EngineConfig& config,
                                 const ModelCapabilities& caps) {
  using namespace ::litert::lm;
  ResolvedBackends r;

  const Backend primary = toBackend(config.accelerator);
  r.textChain.push_back(primary);
  if (config.allowFallback && primary != Backend::CPU) {
    // Universal fallback chain: NPU → GPU → CPU on all platforms.
    // GPU is skipped when NPU is not primary (GPU → CPU directly).
    // Engine creation skips NPU if the platform has no NPU driver, falling
    // through to GPU and then CPU via the chain.
    if (primary == Backend::NPU) {
      r.textChain.push_back(Backend::GPU);
    }
    r.textChain.push_back(Backend::CPU);
  }

  // Vision: load only when the model has the section AND the app requested it.
  if (config.enableVision && caps.hasVision) {
    r.visionBackend = toBackend(config.visionAccelerator);
  }

  // Audio: always CPU — LiteRT-LM has no GPU audio path.
  if (config.enableAudio && caps.hasAudio) {
    r.audioBackend = Backend::CPU;
  }

  return r;
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
