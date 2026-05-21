// Static-assert field drift detection: if an IDL field is renamed or retyped,
// these assertions fail at compile time, surfacing IDL/impl mismatch before
// any test binary runs.

#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/ContentPart.h>
#include <cortexkernel/core/ai/ExecutionSettings.h>
#include <cortexkernel/core/memory/Memory.h>
#include <doctest/doctest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ai = ::cortexkernel::core::ai;

// ── AiSettings ──────────────────────────────────────────────────────────
static_assert(std::is_same_v<decltype(ai::AiSettings::model_path), std::string>,
              "model_path must be std::string");
static_assert(std::is_same_v<decltype(ai::AiSettings::allow_fallback), bool>,
              "allow_fallback must be bool");
static_assert(std::is_same_v<decltype(ai::AiSettings::enable_vision), bool>,
              "enable_vision must be bool");
static_assert(
    std::is_same_v<decltype(ai::AiSettings::normalize_embeddings), bool>,
    "normalize_embeddings must be bool");
static_assert(
    std::is_same_v<decltype(ai::AiSettings::wait_timeout_seconds), int32_t>,
    "wait_timeout_seconds must be int32_t");
static_assert(
    std::is_same_v<decltype(ai::AiSettings::model_family), ai::AiModelFamily>,
    "model_family must be AiModelFamily");
static_assert(
    std::is_same_v<decltype(ai::AiSettings::enable_speculative_decoding), bool>,
    "enable_speculative_decoding must be bool");

// ── ExecutionSettings ───────────────────────────────────────────────────────
static_assert(
    std::is_same_v<decltype(ai::ExecutionSettings::temperature), float>,
    "temperature must be float");
static_assert(
    std::is_same_v<decltype(ai::ExecutionSettings::max_tokens), int32_t>,
    "max_tokens must be int32_t");
static_assert(std::is_same_v<decltype(ai::ExecutionSettings::stop_sequences),
                             std::vector<std::string>>,
              "stop_sequences must be std::vector<std::string>");
static_assert(
    std::is_same_v<decltype(ai::ExecutionSettings::enable_thinking), bool>,
    "enable_thinking must be bool");
// ── Core types accessible from MAIN_ONLY consumer ──────────────────────────
static_assert(
    std::is_same_v<decltype(ai::ContentPart::text), std::optional<std::string>>,
    "ContentPart::text must be std::optional<std::string>");

// ── Runtime checks ──────────────────────────────────────────────────────────

TEST_CASE("Gluecodium boundary — AiSettings fields are default-initialized") {
  ai::AiSettings s;
  CHECK(s.model_path.empty());
  CHECK(s.allow_fallback == true);
  CHECK(s.model_family == ai::AiModelFamily::AUTO);
  CHECK(s.enable_speculative_decoding == true);
}

TEST_CASE(
    "Gluecodium boundary — ExecutionSettings fields are default-initialized") {
  ai::ExecutionSettings s;
  CHECK(s.temperature == doctest::Approx(0.0f));
  CHECK(s.max_tokens == 0);
  CHECK(s.enable_thinking == false);
}

TEST_CASE(
    "Gluecodium boundary — Core types accessible alongside MAIN_ONLY Memory") {
  const auto mem = cortexkernel::core::memory::Memory::make("boundary-test");
  ai::ExecutionSettings settings;
  settings.temperature = 1.0f;

  CHECK(mem->greet(cortexkernel::core::memory::LanguageCode::EN) ==
        "Hello, boundary-test!");
  CHECK(settings.temperature == doctest::Approx(1.0f));
}
