#include "LiteRtLmBackendResolver.h"

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmUtils.h"

#include "absl/log/log.h"
#include "runtime/components/model_resources.h"
#include "runtime/engine/engine_settings.h"
#include "runtime/executor/litert_compiled_model_executor_utils.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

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
// GPU is used for vision detection: EngineSettings::CreateDefault is settings
// construction only (no plugin loading), so GPU succeeds even on platforms
// where the GPU executor is absent at runtime (e.g. macOS). CPU vision
// settings creation may fail for GPU-only encoded vision sections, giving a
// false negative. has_value() reflects model file content, not executor
// availability; executor availability is determined later by EngineFactory.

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

  // Pass 5 (runs first): check for MTP drafter sub-model (speculative decoding).
  // Must run before the early returns in Passes 1-3 so multimodal models also
  // get hasMtpDrafter correctly detected.
  {
    auto assets = ::litert::lm::ModelAssets::Create(modelPath);
    if (!assets.ok()) {
      ABSL_LOG(WARNING) << "[CortexKernel] detectModelCapabilities: cannot open model file: "
                        << assets.status().message();
      return caps;
    }
    auto resources = ::litert::lm::BuildLiteRtCompiledModelResources(*assets);
    if (resources.ok()) {
      auto drafter = (*resources)->GetTFLiteModel(
          ::litert::lm::ModelType::kTfLiteMtpDrafter);
      caps.hasMtpDrafter = drafter.ok() && *drafter != nullptr;
    }
  }

  // Pass 1: vision + audio.
  {
    auto assets = ::litert::lm::ModelAssets::Create(modelPath);
    if (!assets.ok()) return caps;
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

  Backend primary = toBackend(config.accelerator);
#if defined(__APPLE__) && defined(TARGET_OS_OSX) && TARGET_OS_OSX
  // Apple Neural Engine (ANE) on M-series chips has no LiteRT-LM delegate.
  // LiteRT NPU support covers Qualcomm QNN and MediaTek NeuroPilot only.
  // Requesting NPU on macOS wastes a creation attempt and may initialise state
  // that interferes with subsequent Metal usage — skip straight to GPU.
  if (primary == Backend::NPU) {
    ABSL_LOG(INFO) << "[CortexKernel] macOS: NPU not supported — starting from GPU.";
    primary = Backend::GPU;
  }
#endif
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

#if defined(__APPLE__) && !(defined(TARGET_OS_OSX) && TARGET_OS_OSX)
  // iOS: Metal prebuilt has wrong architecture for third-party apps (broken upstream).
  // Default visionBackend to nullopt rather than trusting probeMultimodalOnInit=false
  // (which skips the probe, leaving Fail-mode-B risk on first inference).
  // TODO: re-enable when checkMultimodalSupport() API is available from LiteRT-LM.
  if (r.visionBackend.has_value()) {
    ABSL_LOG(WARNING) << "[CortexKernel] iOS: GPU vision disabled — "
                      << "Metal prebuilt not available for third-party apps. "
                      << "Vision will be unavailable until checkMultimodalSupport() "
                      << "API lands upstream.";
    r.visionBackend = std::nullopt;
  }
#endif

  // Audio: always CPU — LiteRT-LM has no GPU audio path.
  if (config.enableAudio && caps.hasAudio) {
    r.audioBackend = Backend::CPU;
  }

  return r;
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
