#include "LiteRtLmConstraintMapping.h"

#ifdef LITEKERNEL_WITH_LITERTLM

namespace litekernel::litertlm {

namespace ai = ::litekernel::core::ai;
namespace {
using ai::ConstraintType;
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
    const std::optional<ai::ConstrainedDecoding>& decoding) {
  if (!decoding.has_value()) return std::nullopt;
  ::litert::lm::LlGuidanceConstraintArg arg;
  arg.constraint_type = ToLiteRtLmConstraintType(decoding->type);
  arg.constraint_string = decoding->constraint;
  return ::litert::lm::ConstraintArg{std::move(arg)};
}

}  // namespace litekernel::litertlm

#endif  // LITEKERNEL_WITH_LITERTLM
