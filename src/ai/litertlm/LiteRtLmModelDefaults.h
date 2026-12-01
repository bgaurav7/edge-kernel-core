#pragma once

#ifdef LITEKERNEL_WITH_LITERTLM

#include <litekernel/core/ai/AiSettings.h>

namespace litekernel::litertlm {

namespace ai = ::litekernel::core::ai;
// Per-family sampler defaults applied when the caller passes zero (meaning
// "no preference"). A value of 0.0 means "don't override" — the model
// metadata defaults remain active. Non-zero values are applied only when the
// corresponding ExecutionSettings field is 0.
struct ModelDefaults {
  float temperature = 0.0f;  // 0 = don't override
  float topP = 0.0f;         // 0 = don't override
};

// Returns sampler defaults for the given family.
// Values are sourced from each model family's official documentation.
ModelDefaults defaultsForFamily(ai::AiModelFamily family,
                                bool thinkingEnabled = false);

}  // namespace litekernel::litertlm

#endif  // LITEKERNEL_WITH_LITERTLM
