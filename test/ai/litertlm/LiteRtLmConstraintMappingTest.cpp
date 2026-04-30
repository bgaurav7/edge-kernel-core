#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmConstraintMapping.h"

#include <com/cortexswarm/cortexkernel/core/ConstrainedDecoding.h>
#include <com/cortexswarm/cortexkernel/core/ConstraintType.h>

namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_lm = cortexkernel::litertlm;

TEST_SUITE("LiteRtLmConstraintMapping") {

  TEST_CASE("ToLiteRtLmConstraintType maps REGEX") {
    CHECK(ck_lm::ToLiteRtLmConstraintType(ck_core::ConstraintType::REGEX) ==
          ::litert::lm::LlgConstraintType::kRegex);
  }

  TEST_CASE("ToLiteRtLmConstraintType maps JSON_SCHEMA") {
    CHECK(ck_lm::ToLiteRtLmConstraintType(ck_core::ConstraintType::JSON_SCHEMA) ==
          ::litert::lm::LlgConstraintType::kJsonSchema);
  }

  TEST_CASE("ToLiteRtLmConstraintType maps GRAMMAR") {
    CHECK(ck_lm::ToLiteRtLmConstraintType(ck_core::ConstraintType::GRAMMAR) ==
          ::litert::lm::LlgConstraintType::kLark);
  }

  TEST_CASE("ToLiteRtLmConstraintArg returns nullopt when absent") {
    std::optional<ck_core::ConstrainedDecoding> absent = std::nullopt;
    auto result = ck_lm::ToLiteRtLmConstraintArg(absent);
    CHECK(!result.has_value());
  }

  TEST_CASE("ToLiteRtLmConstraintArg maps regex constraint") {
    ck_core::ConstrainedDecoding cd;
    cd.type = ck_core::ConstraintType::REGEX;
    cd.constraint = "[0-9]+";
    auto result = ck_lm::ToLiteRtLmConstraintArg(cd);
    REQUIRE(result.has_value());
    const auto& arg = std::get<::litert::lm::LlGuidanceConstraintArg>(*result);
    CHECK(arg.constraint_type == ::litert::lm::LlgConstraintType::kRegex);
    CHECK(arg.constraint_string == "[0-9]+");
  }

  TEST_CASE("ToLiteRtLmConstraintArg maps json_schema constraint") {
    ck_core::ConstrainedDecoding cd;
    cd.type = ck_core::ConstraintType::JSON_SCHEMA;
    cd.constraint = R"({"type":"object","properties":{"name":{"type":"string"}}})";
    auto result = ck_lm::ToLiteRtLmConstraintArg(cd);
    REQUIRE(result.has_value());
    const auto& arg = std::get<::litert::lm::LlGuidanceConstraintArg>(*result);
    CHECK(arg.constraint_type == ::litert::lm::LlgConstraintType::kJsonSchema);
    CHECK(arg.constraint_string == R"({"type":"object","properties":{"name":{"type":"string"}}})");
  }

  TEST_CASE("ToLiteRtLmConstraintArg maps grammar constraint") {
    ck_core::ConstrainedDecoding cd;
    cd.type = ck_core::ConstraintType::GRAMMAR;
    cd.constraint = "start: \"yes\" | \"no\"";
    auto result = ck_lm::ToLiteRtLmConstraintArg(cd);
    REQUIRE(result.has_value());
    const auto& arg = std::get<::litert::lm::LlGuidanceConstraintArg>(*result);
    CHECK(arg.constraint_type == ::litert::lm::LlgConstraintType::kLark);
    CHECK(arg.constraint_string == "start: \"yes\" | \"no\"");
  }
}

#endif  // CK_WITH_LITERTLM
