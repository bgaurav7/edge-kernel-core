// Static-assert field drift detection: if an IDL field is renamed or retyped,
// these assertions fail at compile time, surfacing IDL/impl mismatch before
// any test binary runs.

#include <doctest/doctest.h>

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>

#include <cortexkernel/memory/inmemory/Memory.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace lime_ai = com::cortexswarm::cortexkernel::ai::litertlm;
namespace lime_core = com::cortexswarm::cortexkernel::core;

// ── LiteRtLmSettings ──────────────────────────────────────────────────────────
static_assert(std::is_same_v<decltype(lime_ai::LiteRtLmSettings::model_path), std::string>,
              "model_path must be std::string");
static_assert(std::is_same_v<decltype(lime_ai::LiteRtLmSettings::allow_fallback), bool>,
              "allow_fallback must be bool");
static_assert(std::is_same_v<decltype(lime_ai::LiteRtLmSettings::enable_vision), bool>,
              "enable_vision must be bool");
static_assert(std::is_same_v<decltype(lime_ai::LiteRtLmSettings::normalize_embeddings), bool>,
              "normalize_embeddings must be bool");
static_assert(std::is_same_v<decltype(lime_ai::LiteRtLmSettings::wait_timeout_seconds), int32_t>,
              "wait_timeout_seconds must be int32_t");
static_assert(
    std::is_same_v<decltype(lime_ai::LiteRtLmSettings::tool_result_format),
                   std::optional<lime_ai::LiteRtLmToolResultFormat>>,
    "tool_result_format must be std::optional<LiteRtLmToolResultFormat>");
static_assert(
    std::is_same_v<decltype(lime_ai::LiteRtLmSettings::model_family),
                   lime_ai::LiteRtLmModelFamily>,
    "model_family must be LiteRtLmModelFamily");
static_assert(std::is_same_v<decltype(lime_ai::LiteRtLmSettings::enable_speculative_decoding),
                              bool>,
              "enable_speculative_decoding must be bool");

// ── ExecutionSettings ───────────────────────────────────────────────────────
static_assert(std::is_same_v<decltype(lime_core::ExecutionSettings::temperature), float>,
              "temperature must be float");
static_assert(std::is_same_v<decltype(lime_core::ExecutionSettings::max_tokens), int32_t>,
              "max_tokens must be int32_t");
static_assert(
    std::is_same_v<decltype(lime_core::ExecutionSettings::stop_sequences),
                   std::vector<std::string>>,
    "stop_sequences must be std::vector<std::string>");
static_assert(std::is_same_v<decltype(lime_core::ExecutionSettings::enable_thinking), bool>,
              "enable_thinking must be bool");
// ── Core types accessible from MAIN_ONLY consumer ──────────────────────────
static_assert(
    std::is_same_v<decltype(lime_core::ContentPart::text), std::optional<std::string>>,
    "ContentPart::text must be std::optional<std::string>");

// ── Runtime checks ──────────────────────────────────────────────────────────

TEST_CASE("Gluecodium boundary — LiteRtLmSettings fields are default-initialized") {
  lime_ai::LiteRtLmSettings s;
  CHECK(s.model_path.empty());
  CHECK(s.allow_fallback == true);
  CHECK_FALSE(s.tool_result_format.has_value());
  CHECK(s.model_family == lime_ai::LiteRtLmModelFamily::AUTO);
  CHECK(s.enable_speculative_decoding == true);
}

TEST_CASE("Gluecodium boundary — ExecutionSettings fields are default-initialized") {
  lime_core::ExecutionSettings s;
  CHECK(s.temperature == doctest::Approx(0.0f));
  CHECK(s.max_tokens == 0);
  CHECK(s.enable_thinking == false);
}

TEST_CASE("Gluecodium boundary — Core types accessible alongside MAIN_ONLY Memory") {
  const auto mem = cortexkernel::memory::inmemory::Memory::make("boundary-test");
  lime_core::ExecutionSettings settings;
  settings.temperature = 1.0f;

  CHECK(mem->greet(cortexkernel::memory::inmemory::LanguageCode::EN) ==
        "Hello, boundary-test!");
  CHECK(settings.temperature == doctest::Approx(1.0f));
}
