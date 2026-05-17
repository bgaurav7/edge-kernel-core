#pragma once

#include <optional>

#include <cortexkernel/core/ConstrainedDecoding.h>

#ifdef CK_WITH_LITERTLM
#include "runtime/components/constrained_decoding/constraint_provider_config.h"
#include "runtime/components/constrained_decoding/llg_constraint_config.h"
#endif

namespace cortexkernel::litertlm {

#ifdef CK_WITH_LITERTLM

::litert::lm::LlgConstraintType ToLiteRtLmConstraintType(
    cortexkernel::core::ConstraintType type);

// Returns nullopt when decoding is absent (no constrained decoding).
std::optional<::litert::lm::ConstraintArg> ToLiteRtLmConstraintArg(
    const std::optional<cortexkernel::core::ConstrainedDecoding>& decoding);

#endif

}  // namespace cortexkernel::litertlm
