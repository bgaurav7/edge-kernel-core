#pragma once

#include <litekernel/core/ai/ConstrainedDecoding.h>

#include <optional>

#ifdef LITEKERNEL_WITH_LITERTLM
#include "runtime/components/constrained_decoding/constraint_provider_config.h"
#include "runtime/components/constrained_decoding/llg_constraint_config.h"
#endif

namespace litekernel::litertlm {

namespace ai = ::litekernel::core::ai;
#ifdef LITEKERNEL_WITH_LITERTLM

::litert::lm::LlgConstraintType ToLiteRtLmConstraintType(
    ai::ConstraintType type);

// Returns nullopt when decoding is absent (no constrained decoding).
std::optional<::litert::lm::ConstraintArg> ToLiteRtLmConstraintArg(
    const std::optional<ai::ConstrainedDecoding>& decoding);

#endif

}  // namespace litekernel::litertlm
