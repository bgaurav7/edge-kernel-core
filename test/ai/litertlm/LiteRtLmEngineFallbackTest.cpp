// Engine creation fallback and the tier it reports. No model needed: vendor
// engine creation is replaced by a script of successes and failures.

#include <doctest/doctest.h>

#include <functional>
#include <optional>
#include <vector>

#include "LiteRtLmEngineFallback.h"

namespace llm = ::litekernel::litertlm;
namespace runtime = ::litekernel::ai::runtime;
using ::litert::lm::Backend;
using Tier = llm::EngineCreationTier;

namespace {

struct Call {
  Backend text;
  std::optional<Backend> vision;
  std::optional<Backend> audio;
};

struct Setup {
  llm::EngineConfig config;
  llm::ModelCapabilities capabilities;
  llm::ResolvedBackends resolved;
  runtime::GpuHealthState health;
  std::vector<Call> calls;

  // Multimodal request on GPU with CPU behind it.
  Setup() {
    config.enableVision = true;
    config.enableAudio = true;
    config.allowModalityFallback = true;
    capabilities.hasVision = true;
    capabilities.hasAudio = true;
    resolved.textChain = {Backend::GPU, Backend::CPU};
    resolved.visionBackend = Backend::GPU;
    resolved.audioBackend = Backend::CPU;
  }

  std::optional<llm::FallbackOutcome> run(
      std::function<bool(const Call&)> works,
      const char* error = "OpenCL failed") {
    return llm::createWithFallback(
        config, capabilities, resolved, health,
        [&](Backend text, std::optional<Backend> vision,
            std::optional<Backend> audio) {
          calls.push_back({text, vision, audio});
          return works(calls.back()) ? absl::OkStatus()
                                     : absl::InternalError(error);
        });
  }
};

bool isTier(const std::optional<llm::FallbackOutcome>& outcome, Tier tier) {
  return outcome && outcome->tier == tier;
}

}  // namespace

TEST_SUITE("LiteRtLm engine fallback") {
  TEST_CASE("the requested backends are used when they work") {
    Setup s;

    const auto outcome = s.run([](const Call&) { return true; });

    CHECK(isTier(outcome, Tier::REQUESTED));
    CHECK(outcome->vision_available);
    CHECK(outcome->audio_available);
    CHECK(s.calls.size() == 1);
  }

  TEST_CASE("a failing GPU vision backend moves modalities to CPU") {
    Setup s;

    const auto outcome =
        s.run([](const Call& c) { return c.vision == Backend::CPU; });

    CHECK(isTier(outcome, Tier::CPU_MODALITIES));
    CHECK(outcome->vision_available);
    CHECK(s.calls.size() == 2);
  }

  TEST_CASE("text only is the last resort and reports no modalities") {
    Setup s;

    const auto outcome = s.run(
        [](const Call& c) { return !c.vision && !c.audio; });

    CHECK(isTier(outcome, Tier::TEXT_ONLY));
    CHECK_FALSE(outcome->vision_available);
    CHECK_FALSE(outcome->audio_available);
    CHECK(s.calls.size() == 3);
  }

  TEST_CASE("without modality fallback each text backend is tried once") {
    Setup s;
    s.config.allowModalityFallback = false;

    const auto outcome = s.run([](const Call&) { return false; });

    CHECK_FALSE(outcome.has_value());
    CHECK(s.calls.size() == 2);
  }

  TEST_CASE("a GPU failure falls back to CPU and marks the GPU") {
    Setup s;

    const auto outcome =
        s.run([](const Call& c) { return c.text == Backend::CPU; });

    CHECK(isTier(outcome, Tier::CPU));
    CHECK(s.health.isGpuPoisoned());
  }

  TEST_CASE("a marked GPU is not tried") {
    Setup s;
    s.health.androidGpuPoisoned = true;

    const auto outcome = s.run([](const Call&) { return true; });

    CHECK(isTier(outcome, Tier::CPU));
    REQUIRE(s.calls.size() == 1);
    CHECK(static_cast<int>(s.calls[0].text) == static_cast<int>(Backend::CPU));
  }

  TEST_CASE("a CPU failure does not mark the GPU") {
    Setup s;
    s.resolved.textChain = {Backend::CPU};

    const auto outcome = s.run([](const Call&) { return false; });

    CHECK_FALSE(outcome.has_value());
    CHECK_FALSE(s.health.isGpuPoisoned());
  }

  TEST_CASE("a modality the model lacks is not reported as available") {
    Setup s;
    s.capabilities.hasVision = false;

    const auto outcome = s.run([](const Call&) { return true; });

    REQUIRE(outcome.has_value());
    CHECK_FALSE(outcome->vision_available);
    CHECK(outcome->audio_available);
  }
}
