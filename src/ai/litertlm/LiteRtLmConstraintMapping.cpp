#include "LiteRtLmConstraintMapping.h"

#ifdef CK_WITH_LITERTLM

namespace cortexkernel::litertlm {

namespace {
using com::cortexswarm::cortexkernel::core::ConstraintType;
}

::litert::lm::LlgConstraintType ToLiteRtLmConstraintType(ConstraintType type) {
  switch (type) {
    case ConstraintType::REGEX:
      return ::litert::lm::LlgConstraintType::kRegex;
    case ConstraintType::JSON_SCHEMA:
      return ::litert::lm::LlgConstraintType::kJsonSchema;
    case ConstraintType::GRAMMAR:
      return ::litert::lm::LlgConstraintType::kLark;
  }
  return ::litert::lm::LlgConstraintType::kRegex;
}

std::optional<::litert::lm::ConstraintArg> ToLiteRtLmConstraintArg(
    const std::optional<com::cortexswarm::cortexkernel::core::ConstrainedDecoding>& decoding) {
  if (!decoding.has_value()) return std::nullopt;
  ::litert::lm::LlGuidanceConstraintArg arg;
  arg.constraint_type = ToLiteRtLmConstraintType(decoding->type);
  arg.constraint_string = decoding->constraint;
  return ::litert::lm::ConstraintArg{std::move(arg)};
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
