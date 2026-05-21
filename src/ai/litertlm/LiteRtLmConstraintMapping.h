#pragma once

#include <cortexkernel/core/ai/ConstrainedDecoding.h>

#include <optional>

#ifdef CK_WITH_LITERTLM
#include "runtime/components/constrained_decoding/constraint_provider_config.h"
#include "runtime/components/constrained_decoding/llg_constraint_config.h"
#endif

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
#ifdef CK_WITH_LITERTLM

::litert::lm::LlgConstraintType ToLiteRtLmConstraintType(
    ai::ConstraintType type);

// Returns nullopt when decoding is absent (no constrained decoding).
std::optional<::litert::lm::ConstraintArg> ToLiteRtLmConstraintArg(
    const std::optional<ai::ConstrainedDecoding>& decoding);

#endif

}  // namespace cortexkernel::litertlm
