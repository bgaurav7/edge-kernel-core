#include <doctest/doctest.h>

#ifdef EDGEKERNEL_WITH_LITERTLM

#include <edgekernel/core/ai/AiSettings.h>

#include "LiteRtLmModelDefaults.h"

namespace {

namespace ai = ::edgekernel::core::ai;
namespace litertlm = ::edgekernel::litertlm;
using MF = ai::AiModelFamily;
}  // namespace

TEST_SUITE("LiteRtLmModelDefaults") {
  TEST_CASE("Qwen3 non-thinking defaults") {
    auto d = litertlm::defaultsForFamily(MF::QWEN3, false);
    CHECK(d.temperature == doctest::Approx(0.7f));
    CHECK(d.topP == doctest::Approx(0.8f));
  }

  TEST_CASE("Qwen3 thinking defaults") {
    auto d = litertlm::defaultsForFamily(MF::QWEN3, true);
    CHECK(d.temperature == doctest::Approx(0.6f));
    CHECK(d.topP == doctest::Approx(0.95f));
  }

  TEST_CASE("Qwen2.5 defaults") {
    auto d = litertlm::defaultsForFamily(MF::QWEN2_5);
    CHECK(d.temperature == doctest::Approx(0.7f));
    CHECK(d.topP == doctest::Approx(0.8f));
  }

  TEST_CASE("Gemma4 defaults") {
    auto d = litertlm::defaultsForFamily(MF::GEMMA4);
    CHECK(d.temperature == doctest::Approx(1.0f));
    CHECK(d.topP == doctest::Approx(0.94f));
  }

  TEST_CASE("Gemma3 defaults") {
    auto d = litertlm::defaultsForFamily(MF::GEMMA3);
    CHECK(d.temperature == doctest::Approx(1.0f));
    CHECK(d.topP == doctest::Approx(0.95f));
  }

  TEST_CASE("DeepSeek-R1 defaults") {
    auto d = litertlm::defaultsForFamily(MF::DEEPSEEK_R1);
    CHECK(d.temperature == doctest::Approx(0.6f));
    CHECK(d.topP == doctest::Approx(0.95f));
  }

  TEST_CASE("SmolLM3 defaults") {
    auto d = litertlm::defaultsForFamily(MF::SMOLLM3);
    CHECK(d.temperature == doctest::Approx(0.35f));
    CHECK(d.topP == doctest::Approx(0.95f));
  }

  TEST_CASE("GENERIC returns zero (no override)") {
    auto d = litertlm::defaultsForFamily(MF::GENERIC);
    CHECK(d.temperature == doctest::Approx(0.0f));
    CHECK(d.topP == doctest::Approx(0.0f));
  }

  TEST_CASE("LLAMA3 returns zero (no override)") {
    auto d = litertlm::defaultsForFamily(MF::LLAMA3);
    CHECK(d.temperature == doctest::Approx(0.0f));
    CHECK(d.topP == doctest::Approx(0.0f));
  }
}

#endif  // EDGEKERNEL_WITH_LITERTLM
