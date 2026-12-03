#include "LiteRtLmModelDefaults.h"

#ifdef EDGEKERNEL_WITH_LITERTLM

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;
ModelDefaults defaultsForFamily(ai::AiModelFamily family,
                                bool thinkingEnabled) {
  using MF = ai::AiModelFamily;
  switch (family) {
    case MF::QWEN3:
      // Qwen3 technical report: temperature=0.6, topP=0.95 for thinking;
      // temperature=0.7, topP=0.8 for non-thinking (standard) mode.
      if (thinkingEnabled) return {.temperature = 0.6f, .topP = 0.95f};
      return {.temperature = 0.7f, .topP = 0.8f};

    case MF::QWEN2_5:
      // Qwen2.5 recommended: temperature=0.7, topP=0.8.
      return {.temperature = 0.7f, .topP = 0.8f};

    case MF::QWEN2:
      // Qwen2 recommended: temperature=0.7, topP=0.8.
      return {.temperature = 0.7f, .topP = 0.8f};

    case MF::GEMMA4:
      // Gemma 4 model card: temperature=1.0, topP=0.94.
      return {.temperature = 1.0f, .topP = 0.94f};

    case MF::GEMMA3:
      // Gemma 3 model card: temperature=1.0, topP=0.95.
      return {.temperature = 1.0f, .topP = 0.95f};

    case MF::DEEPSEEK_R1:
      // DeepSeek-R1 recommendation: temperature=0.6 for thinking.
      return {.temperature = 0.6f, .topP = 0.95f};

    case MF::SMOLLM3:
      // SmolLM3 model card: temperature=0.35 recommended.
      return {.temperature = 0.35f, .topP = 0.95f};

    case MF::PHI4:
      // Phi-4 model card: temperature=0.0 (deterministic) as baseline.
      // Leave at 0 to not override model defaults.
      return {};

    default:
      // All other families: don't override model-embedded sampler metadata.
      return {};
  }
}

}  // namespace edgekernel::litertlm

#endif  // EDGEKERNEL_WITH_LITERTLM
