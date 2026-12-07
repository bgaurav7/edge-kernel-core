#include <doctest/doctest.h>
#include <edgekernel/core/ai/AiSettings.h>

#include <string>

#include "LiteRtLmEngineConfigJson.h"

namespace {

namespace ai = ::edgekernel::core::ai;
namespace litertlm = ::edgekernel::litertlm;

}  // namespace

TEST_SUITE("LiteRtLmEngineConfigJson") {
  TEST_CASE("empty string yields the defaults") {
    const auto cfg = litertlm::deserializeEngineConfig("");
    REQUIRE(cfg.has_value());
    CHECK(cfg->accelerator == ai::AiAccelerator::AUTO);
    CHECK(cfg->allowFallback);
  }

  TEST_CASE("a serialized config round-trips") {
    litertlm::EngineConfig in;
    in.modelPath = "m.task";
    in.accelerator = ai::AiAccelerator::NPU;
    in.historyOverflowPolicy = ai::AiHistoryOverflowPolicy::ROLLING_WINDOW;
    in.modelFamily = ai::AiModelFamily::GENERIC;
    in.maxHistoryTokens = 512;
    const auto out =
        litertlm::deserializeEngineConfig(litertlm::serializeEngineConfig(in));
    REQUIRE(out.has_value());
    CHECK(out->modelPath == "m.task");
    CHECK(out->accelerator == ai::AiAccelerator::NPU);
    CHECK(out->historyOverflowPolicy ==
          ai::AiHistoryOverflowPolicy::ROLLING_WINDOW);
    CHECK(out->modelFamily == ai::AiModelFamily::GENERIC);
    CHECK(out->maxHistoryTokens == 512);
  }

  TEST_CASE("an enum value out of range is rejected") {
    CHECK_FALSE(litertlm::deserializeEngineConfig(R"({"accelerator":4})"));
    CHECK_FALSE(litertlm::deserializeEngineConfig(R"({"accelerator":-1})"));
    CHECK_FALSE(
        litertlm::deserializeEngineConfig(R"({"visionAccelerator":99})"));
    CHECK_FALSE(
        litertlm::deserializeEngineConfig(R"({"audioAccelerator":99})"));
    CHECK_FALSE(
        litertlm::deserializeEngineConfig(R"({"historyOverflowPolicy":3})"));
    CHECK_FALSE(litertlm::deserializeEngineConfig(R"({"modelFamily":17})"));
    CHECK_FALSE(
        litertlm::deserializeEngineConfig(R"({"modelFamily":4294967296})"));
  }

  TEST_CASE("an enum value that is not an integer is rejected") {
    CHECK_FALSE(litertlm::deserializeEngineConfig(R"({"accelerator":1.5})"));
    CHECK_FALSE(litertlm::deserializeEngineConfig(R"({"accelerator":"GPU"})"));
  }

  TEST_CASE("the last valid value of each enum is accepted") {
    CHECK(litertlm::deserializeEngineConfig(R"({"accelerator":3})"));
    CHECK(litertlm::deserializeEngineConfig(R"({"historyOverflowPolicy":2})"));
    CHECK(litertlm::deserializeEngineConfig(R"({"modelFamily":16})"));
  }

  TEST_CASE("malformed JSON or a wrong field type is rejected") {
    CHECK_FALSE(litertlm::deserializeEngineConfig("{not json"));
    CHECK_FALSE(litertlm::deserializeEngineConfig(R"({"modelPath":5})"));
    CHECK_FALSE(
        litertlm::deserializeEngineConfig(R"({"allowFallback":"yes"})"));
    CHECK_FALSE(litertlm::deserializeEngineConfig("[1,2]"));
  }
}
