#pragma once

#include <cortexkernel/core/ai/AiSettings.h>

#include <string>

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;

enum class EngineCreationTier {
  REQUESTED,
  CPU,
  CPU_MODALITIES,
  TEXT_ONLY,
};

struct EngineConfig {
  std::string modelPath;
  ai::AiAccelerator accelerator = ai::AiAccelerator::AUTO;
  // Controls TEXT-BACKEND chain fallback only: when true, lower-tier text
  // backends (GPU→CPU, NPU→GPU→CPU) are appended to the chain by
  // resolveBackends().  Modality-tier fallback (Tier 2 CPU vision, Tier 3
  // text-only) is controlled separately by allowModalityFallback.
  // NOTE: The name "allowFallback" is a historical artifact of the IDL-exposed
  // public API (Swift .swiftinterface, Android Kotlin) and cannot be renamed
  // without breaking ABI.  Despite the generic name, it only affects the text
  // backend chain — NOT modality tier progression.
  bool allowFallback = true;
  // Alias for allowFallback. Prefer this name in new code: it clarifies scope
  // (text-backend chain only). allowFallback is kept for ABI compatibility.
  [[deprecated(
      "Use allowTextBackendFallback in new code; allowFallback is identical "
      "but misleadingly named")]]
  bool& allowTextBackendFallback() {
    return allowFallback;
  }
  [[deprecated(
      "Use allowTextBackendFallback in new code; allowFallback is identical "
      "but misleadingly named")]]
  bool allowTextBackendFallback() const {
    return allowFallback;
  }
  bool enableVision = false;
  bool enableAudio = false;
  ai::AiAccelerator visionAccelerator = ai::AiAccelerator::GPU;
  ai::AiAccelerator audioAccelerator = ai::AiAccelerator::CPU;
  int waitTimeoutSeconds = 30;
  // Whether to attempt Tier 2 (CPU modalities) and Tier 3 (text-only) when the
  // requested vision/audio backend fails. When false, creation fails
  // immediately if Tier 1 fails rather than degrading silently.
  bool allowModalityFallback = true;
  // Whether to run a short probe inference after GPU vision engine creation to
  // catch Fail-mode-B: Engine::CreateEngine returns ok but inference crashes at
  // runtime (e.g. Pixel 8 Pro / Tensor G3 without OpenCL; iOS wrong-arch
  // dylib). PRODUCTION: always leave true.  Disabling suppresses the safety net
  // and will produce an unexplained SIGSEGV on affected devices at first real
  // inference. TEST-ONLY: set false to skip ~200-500ms probe overhead on
  // known-good devices. If you set this false in non-test code, vision crashes
  // become your problem.
  bool probeMultimodalOnInit = true;
  // Overrides the 1×1 JPEG used by the vision probe (see LiteRtLmProbeImage.h).
  // Leave empty to use the built-in kDefaultProbeImageBase64. Only set in tests
  // that need a specific probe image — production code always uses the default.
  std::string probeImageBase64;
  // KV cache overflow policy — applied before every SendMessage call.
  ai::AiHistoryOverflowPolicy historyOverflowPolicy =
      ai::AiHistoryOverflowPolicy::STOP;
  // Maximum safe prefill tokens (0 = use
  // core::ai::runtime::TokenBudgetEstimator::kSafePrefillBudget).
  int maxHistoryTokens = 0;
  // Enable MTP speculative decoding when the model contains a drafter
  // sub-model. Only takes effect when hasMtpDrafter=true in detected
  // ModelCapabilities.
  bool enableSpeculativeDecoding = true;
  // Model family hint for behaviour-specific defaults (sampler params, thinking
  // channels, constrained-decoding format). AUTO detects from the model
  // filename at session creation time.
  ai::AiModelFamily modelFamily = ai::AiModelFamily::AUTO;
};

struct EmbeddingSessionConfig {
  std::string modelPath;
  int embeddingDimension = 0;
  ai::AiAccelerator accelerator = ai::AiAccelerator::CPU;
  bool allowFallback = true;
};

}  // namespace cortexkernel::litertlm
