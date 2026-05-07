#pragma once

#ifdef CK_WITH_LITERTLM

namespace cortexkernel::litertlm {

// Static capabilities read from the model file before the engine is created.
// Populated by detectModelCapabilities() in LiteRtLmBackendResolver.
struct ModelCapabilities {
  bool hasVision = false;
  bool hasAudio = false;
  // From LlmMetadata::max_num_tokens(). 0 means the field was not present in
  // the model file — callers should fall back to LiteRtLmTokenEstimator defaults.
  int contextWindowTokens = 0;
};

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
