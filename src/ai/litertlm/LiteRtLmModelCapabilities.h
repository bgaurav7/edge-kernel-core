#pragma once

#ifdef EDGEKERNEL_WITH_LITERTLM

namespace edgekernel::litertlm {

// Static capabilities read from the model file before the engine is created.
// Populated by detectModelCapabilities() in LiteRtLmBackendResolver.
struct ModelCapabilities {
  bool hasVision = false;
  bool hasAudio = false;
  // Model ships a kTfLiteAux section — the pre-compiled NPU binary for
  // Qualcomm QNN / MediaTek NeuroPilot.  When false the NPU backend is skipped
  // immediately rather than paying one failed EngineFactory::CreateDefault
  // call.
  bool hasNpuSections = false;
  // Model ships an MTP drafter sub-model (kTfLiteMtpDrafter). When true,
  // enable_speculative_decoding can be set on EngineSettings for >2x decode
  // throughput. Requires a model downloaded after 2026-05-05 for Gemma 4.
  bool hasMtpDrafter = false;
  // From LlmMetadata::max_num_tokens(). 0 means the field was not present in
  // the model file — callers should fall back to
  // core::ai::runtime::TokenBudgetEstimator defaults.
  int contextWindowTokens = 0;
};

}  // namespace edgekernel::litertlm

#endif  // EDGEKERNEL_WITH_LITERTLM
