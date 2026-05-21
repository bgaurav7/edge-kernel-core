#include <doctest/doctest.h>

#include <cortexkernel/core/ai/ConstrainedDecoding.h>

#include "LiteRtLmConstraintMapping.h"

namespace ai = ::cortexkernel::core::ai;
namespace litertlm = ::cortexkernel::litertlm;

TEST_SUITE("LiteRtLmConstraintMapping") {
  TEST_CASE("ToLiteRtLmConstraintType maps REGEX") {
    CHECK(litertlm::ToLiteRtLmConstraintType(ai::ConstraintType::REGEX) ==
          ::litert::lm::LlgConstraintType::kRegex);
  }

  TEST_CASE("ToLiteRtLmConstraintType maps JSON_SCHEMA") {
    CHECK(litertlm::ToLiteRtLmConstraintType(ai::ConstraintType::JSON_SCHEMA) ==
          ::litert::lm::LlgConstraintType::kJsonSchema);
  }

  TEST_CASE("ToLiteRtLmConstraintType maps GRAMMAR") {
    CHECK(litertlm::ToLiteRtLmConstraintType(ai::ConstraintType::GRAMMAR) ==
          ::litert::lm::LlgConstraintType::kLark);
  }

  TEST_CASE("ToLiteRtLmConstraintArg returns nullopt when absent") {
    std::optional<ai::ConstrainedDecoding> absent = std::nullopt;
    auto result = litertlm::ToLiteRtLmConstraintArg(absent);
    CHECK(!result.has_value());
  }

  TEST_CASE("ToLiteRtLmConstraintArg maps regex constraint") {
    ai::ConstrainedDecoding cd;
    cd.type = ai::ConstraintType::REGEX;
    cd.constraint = "[0-9]+";
    auto result = litertlm::ToLiteRtLmConstraintArg(cd);
    REQUIRE(result.has_value());
    const auto& arg = std::get<::litert::lm::LlGuidanceConstraintArg>(*result);
    CHECK(arg.constraint_type == ::litert::lm::LlgConstraintType::kRegex);
    CHECK(arg.constraint_string == "[0-9]+");
  }

  TEST_CASE("ToLiteRtLmConstraintArg maps json_schema constraint") {
    ai::ConstrainedDecoding cd;
    cd.type = ai::ConstraintType::JSON_SCHEMA;
    cd.constraint =
        R"({"type":"object","properties":{"name":{"type":"string"}}})";
    auto result = litertlm::ToLiteRtLmConstraintArg(cd);
    REQUIRE(result.has_value());
    const auto& arg = std::get<::litert::lm::LlGuidanceConstraintArg>(*result);
    CHECK(arg.constraint_type == ::litert::lm::LlgConstraintType::kJsonSchema);
    CHECK(arg.constraint_string ==
          R"({"type":"object","properties":{"name":{"type":"string"}}})");
  }

  TEST_CASE("ToLiteRtLmConstraintArg maps grammar constraint") {
    ai::ConstrainedDecoding cd;
    cd.type = ai::ConstraintType::GRAMMAR;
    cd.constraint = "start: \"yes\" | \"no\"";
    auto result = litertlm::ToLiteRtLmConstraintArg(cd);
    REQUIRE(result.has_value());
    const auto& arg = std::get<::litert::lm::LlGuidanceConstraintArg>(*result);
    CHECK(arg.constraint_type == ::litert::lm::LlgConstraintType::kLark);
    CHECK(arg.constraint_string == "start: \"yes\" | \"no\"");
  }
}
