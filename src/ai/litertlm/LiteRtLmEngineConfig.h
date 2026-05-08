#pragma once

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <string>

namespace cortexkernel::litertlm {

struct EngineConfig {
  std::string modelPath;
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator accelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator::AUTO;
  // Controls text-backend chain fallback only: when true, lower-tier backends
  // (GPU→CPU, NPU→GPU→CPU) are appended to the chain by resolveBackends().
  // Modality-tier fallback (Tier 2 CPU vision, Tier 3 text-only) is controlled
  // separately by allowModalityFallback.
  bool allowFallback = true;
  bool enableVision = false;
  bool enableAudio = false;
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator visionAccelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator::GPU;
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator audioAccelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator::CPU;
  int waitTimeoutSeconds = 30;
  // Whether to attempt Tier 2 (CPU modalities) and Tier 3 (text-only) when the
  // requested vision/audio backend fails. When false, creation fails immediately
  // if Tier 1 fails rather than degrading silently.
  bool allowModalityFallback = true;
  // Whether to run a short probe inference after vision engine creation to catch
  // silent GPU failures (Fail-mode-B: Engine::CreateEngine returns ok but
  // inference fails at runtime, e.g. Pixel 8 Pro / Tensor G3 without OpenCL).
  // Set false to skip probe and save ~200-500ms init time on known-good devices.
  bool probeMultimodalOnInit = true;
  // KV cache overflow policy — applied before every SendMessage call.
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmHistoryOverflowPolicy
      historyOverflowPolicy =
          com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmHistoryOverflowPolicy::STOP;
  // Maximum safe prefill tokens (0 = use LiteRtLmTokenEstimator::kSafePrefillBudget).
  int maxHistoryTokens = 0;
  // Enable MTP speculative decoding when the model contains a drafter sub-model.
  // Only takes effect when hasMtpDrafter=true in detected ModelCapabilities.
  bool enableSpeculativeDecoding = true;
};

}  // namespace cortexkernel::litertlm
