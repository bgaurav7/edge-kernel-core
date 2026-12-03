#include "LiteRtLmBackendResolver.h"

#ifdef EDGEKERNEL_WITH_LITERTLM

#include "LiteRtLmUtils.h"
#include "absl/log/log.h"
#include "runtime/components/model_resources.h"
#include "runtime/engine/engine_settings.h"
#include "runtime/executor/litert_compiled_model_executor_utils.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;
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

  // Pass 0: flatbuffer section scan — no EngineSettings, no GPU plugin.
  // BuildLiteRtCompiledModelResources maps the file once and checks section
  // header tags. No Metal context, no dlopen of accelerator libraries.
  //
  // Why Pass 0 cannot detect hasVision / hasAudio:
  // GetTFLiteModel(kTfLiteVisionEncoder) would return the raw section binary
  // regardless of backend_constraint tags — giving a false positive (section
  // present but GPU-only, unusable on CPU). EngineSettings::CreateDefault
  // enforces backend constraints during section matching, so only Passes 1-3
  // give accurate vision/audio presence relative to the specified backend.
  // kTfLiteMtpDrafter and kTfLiteAux have no backend_constraint ambiguity
  // (drafter runs CPU; NPU sections are simply present or absent), so Pass 0
  // is valid for those two.
  {
    auto assets = ::litert::lm::ModelAssets::Create(modelPath);
    if (!assets.ok()) {
      ABSL_LOG(WARNING)
          << "[EdgeKernel] detectModelCapabilities: cannot open model file: "
          << assets.status().message();
      return caps;
    }
    auto resources = ::litert::lm::BuildLiteRtCompiledModelResources(*assets);
    if (resources.ok()) {
      auto drafter =
          (*resources)
              ->GetTFLiteModel(::litert::lm::ModelType::kTfLiteMtpDrafter);
      caps.hasMtpDrafter = drafter.ok() && *drafter != nullptr;

      auto npu_section =
          (*resources)->GetTFLiteModel(::litert::lm::ModelType::kTfLiteAux);
      caps.hasNpuSections = npu_section.ok() && *npu_section != nullptr;
    }
  }

  // Passes 1–3 use EngineSettings::CreateDefault for modality detection.
  //
  // What CreateDefault does: reads the model flatbuffer, matches the requested
  // backend tag against each executor section header, and builds a settings
  // object.  It does NOT dlopen any GPU/NPU plugin, allocate GPU buffers, load
  // compiled kernels, or touch the Metal/OpenCL context.
  //
  // Why GPU for vision detection: some vision encoder sections carry a
  // backend_constraint:gpu tag.  When CPU is passed, CreateDefault rejects the
  // GPU-tagged section and returns nullopt for vision — a false negative on a
  // model that does have vision.  Passing GPU avoids this; no GPU plugin is
  // loaded during settings construction, so it is safe on all platforms.
  //
  // Audio is always CPU — no equivalent tagging issue exists for audio
  // sections.

  // Pass 1: attempt both modalities simultaneously (fastest path for multimodal
  // models). Early-exit only when BOTH are confirmed.  If only vision is found,
  // we still need Pass 3 to independently confirm audio absence — combined
  // settings may suppress an audio section that an isolated pass would find.
  {
    auto assets = ::litert::lm::ModelAssets::Create(modelPath);
    if (assets.ok()) {
      auto s = ::litert::lm::EngineSettings::CreateDefault(
          std::move(*assets), ::litert::lm::Backend::CPU,
          std::optional<::litert::lm::Backend>{::litert::lm::Backend::GPU},
          std::optional<::litert::lm::Backend>{::litert::lm::Backend::CPU});
      if (s.ok()) {
        caps.hasVision = s->GetVisionExecutorSettings().has_value();
        caps.hasAudio = s->GetAudioExecutorSettings().has_value();
        readMeta(*s);
        if (caps.hasVision && caps.hasAudio) return caps;
      }
    }
  }

  // Pass 2: vision only — skipped when Pass 1 already confirmed vision.
  if (!caps.hasVision) {
    auto assets = ::litert::lm::ModelAssets::Create(modelPath);
    if (assets.ok()) {
      auto s = ::litert::lm::EngineSettings::CreateDefault(
          std::move(*assets), ::litert::lm::Backend::CPU,
          std::optional<::litert::lm::Backend>{::litert::lm::Backend::GPU},
          std::nullopt);
      if (s.ok()) {
        caps.hasVision = s->GetVisionExecutorSettings().has_value();
        readMeta(*s);
      }
    }
  }

  // Pass 3: audio only — always runs when audio not yet confirmed.
  // Runs even when Pass 1 found vision, to independently verify audio absence
  // without the combined vision+audio settings potentially masking it.
  if (!caps.hasAudio) {
    auto assets = ::litert::lm::ModelAssets::Create(modelPath);
    if (assets.ok()) {
      auto s = ::litert::lm::EngineSettings::CreateDefault(
          std::move(*assets), ::litert::lm::Backend::CPU, std::nullopt,
          std::optional<::litert::lm::Backend>{::litert::lm::Backend::CPU});
      if (s.ok()) {
        caps.hasAudio = s->GetAudioExecutorSettings().has_value();
        readMeta(*s);
      }
    }
  }

  // Pass 4: text only — last resort to read contextWindowTokens.
  if (caps.contextWindowTokens == 0) {
    auto assets = ::litert::lm::ModelAssets::Create(modelPath);
    if (assets.ok()) {
      auto s = ::litert::lm::EngineSettings::CreateDefault(
          std::move(*assets), ::litert::lm::Backend::CPU);
      if (s.ok()) readMeta(*s);
    }
  }

  return caps;
}

// ─── resolveBackends ─────────────────────────────────────────────────────────
//
// Standard strategy across all platforms:
//   text  : NPU → GPU → CPU  (NPU skipped where unsupported; see platform
//   notes) vision: GPU → CPU         (GPU first; Tier 2 in defaultCreator
//   retries CPU) audio : CPU               (no GPU audio path in LiteRT-LM)
//
// Platform text-backend support matrix:
//   Android : NPU (Qualcomm QNN / MediaTek NeuroPilot) → GPU (OpenCL) → CPU
//   macOS   : GPU (Metal, reliable) → CPU           [no QNN/NeuroPilot
//   delegate] iOS     : CPU only                              [Metal prebuilt
//   broken for 3rd-party] Windows : GPU (OpenCL, driver-dependent) → CPU  [no
//   NPU integrated yet] Linux   : CPU only                              [GPU
//   not uniformly available]
//
// Vision is set to nullopt when the model has no vision section
// (caps.hasVision=false) or the app did not request it (enableVision=false).
// Same for audio. Setting to nullopt prevents loading the executor and avoids
// spurious creation failures.

ResolvedBackends resolveBackends(const EngineConfig& config,
                                 const ModelCapabilities& caps) {
  using namespace ::litert::lm;
  using Accel = ai::AiAccelerator;
  ResolvedBackends r;

  if (config.accelerator == Accel::AUTO) {
    // Build the full platform-native chain.  allowFallback controls whether
    // lower tiers are included; when false only the best tier is attempted.
#if defined(__ANDROID__)
    if (caps.hasNpuSections) {
      r.textChain.push_back(Backend::NPU);
      // NPU → GPU → CPU when fallback enabled; NPU-only otherwise.
      if (config.allowFallback) {
        r.textChain.push_back(Backend::GPU);
        r.textChain.push_back(Backend::CPU);
      }
    } else {
      // Model lacks kTfLiteAux — skip NPU to avoid a known-failing
      // CreateDefault.
      ABSL_LOG(INFO)
          << "[EdgeKernel] NPU skipped: model has no kTfLiteAux section.";
      r.textChain.push_back(Backend::GPU);
      if (config.allowFallback) r.textChain.push_back(Backend::CPU);
    }
#elif defined(__APPLE__) && !(defined(TARGET_OS_OSX) && TARGET_OS_OSX)
    // iOS Metal GPU supported in v0.11.0.
    // libLiteRtTopKMetalSampler.dylib is absent → token sampling falls back to
    // CPU internally, but transformer + vision encoder run on Metal.
    // Always verify dylib arch: file libLiteRtMetalAccelerator.dylib → arm64.
    r.textChain.push_back(Backend::GPU);
    if (config.allowFallback) r.textChain.push_back(Backend::CPU);
#elif defined(__APPLE__) && defined(TARGET_OS_OSX) && TARGET_OS_OSX
    // macOS: Metal reliable; no QNN/NeuroPilot delegate.
    r.textChain.push_back(Backend::GPU);
    if (config.allowFallback) r.textChain.push_back(Backend::CPU);
#elif defined(_WIN32)
    // Windows: OpenCL (driver-dependent); CPU sampler workaround handled
    // internally.
    r.textChain.push_back(Backend::GPU);
    if (config.allowFallback) r.textChain.push_back(Backend::CPU);
#else
    // Linux / Embedded: AUTO → CPU only.
    // Rationale: Linux is the primary server/CI environment where GPU
    // availability (CUDA, OpenCL) requires explicit driver/runtime
    // configuration that cannot be assumed. AUTO must be conservative to avoid
    // silent init failures in headless environments. Developers who know a GPU
    // is present should request it explicitly (e.g. accelerator=GPU), which
    // gives GPU→CPU with allowFallback. This is the opposite of every other
    // platform but correct for server defaults.
    r.textChain.push_back(Backend::CPU);
#endif
  } else {
    // Explicit accelerator: build NPU → GPU → CPU starting from the chosen
    // tier.
    Backend primary = toBackend(config.accelerator);
#if !defined(__ANDROID__)
    // NPU (Qualcomm QNN, MediaTek NeuroPilot) only on Android.
    if (primary == Backend::NPU) {
      ABSL_LOG(INFO)
          << "[EdgeKernel] NPU not supported on this platform — using GPU.";
      primary = Backend::GPU;
    }
#else
    // Android: also skip NPU when model lacks the compiled section.
    if (primary == Backend::NPU && !caps.hasNpuSections) {
      ABSL_LOG(INFO)
          << "[EdgeKernel] NPU skipped: model has no kTfLiteAux section.";
      primary = Backend::GPU;
    }
#endif
    // (iOS GPU allowed in v0.11.0 — no CPU-force needed)
    r.textChain.push_back(primary);
    if (config.allowFallback && primary != Backend::CPU) {
      if (primary == Backend::NPU) r.textChain.push_back(Backend::GPU);
      r.textChain.push_back(Backend::CPU);
    }
  }

  // Vision: GPU first; Tier 2 in defaultCreator falls back to CPU on failure.
  // nullopt → no vision executor (model has no vision section or app disabled
  // it).
  if (config.enableVision && caps.hasVision) {
    r.visionBackend = toBackend(config.visionAccelerator);
  }

  // iOS v0.11.0: Metal dylib arch fixed — vision encoder runs on GPU.
  // libLiteRtTopKMetalSampler.dylib absent → sampler falls back to CPU
  // internally (performance hit, not a correctness issue). Tier 2 falls back to
  // CPU vision on SIGSEGV via signal-isolated probe (probeVisionExecutorIOS).

  // Audio: always CPU — LiteRT-LM has no GPU audio path on any platform.
  if (config.enableAudio && caps.hasAudio) {
    r.audioBackend = Backend::CPU;
  }

  return r;
}

}  // namespace edgekernel::litertlm

#endif  // EDGEKERNEL_WITH_LITERTLM
