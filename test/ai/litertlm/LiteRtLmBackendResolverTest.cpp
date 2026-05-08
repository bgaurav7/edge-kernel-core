#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmBackendResolver.h"
#include "LiteRtLmEngineConfig.h"

#include "runtime/executor/executor_settings_base.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>

namespace {

namespace ck = cortexkernel::litertlm;
using Accel = com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator;
using Backend = ::litert::lm::Backend;

ck::EngineConfig makeConfig(Accel accel, bool vision, Accel vaccl, bool audio, bool fallback = true) {
  ck::EngineConfig cfg;
  cfg.accelerator = accel;
  cfg.enableVision = vision;
  cfg.visionAccelerator = vaccl;
  cfg.enableAudio = audio;
  cfg.audioAccelerator = Accel::CPU;
  cfg.allowFallback = fallback;
  cfg.allowModalityFallback = true;
  return cfg;
}

ck::ModelCapabilities makeCaps(bool vision, bool audio, int ctx = 0) {
  ck::ModelCapabilities c;
  c.hasVision = vision;
  c.hasAudio = audio;
  c.contextWindowTokens = ctx;
  return c;
}

}  // namespace

TEST_SUITE("LiteRtLmBackendResolver — resolveBackends") {

  TEST_CASE("text-only model: vision and audio backend always nullopt") {
    auto caps = makeCaps(false, false);
    auto resolved = ck::resolveBackends(
        makeConfig(Accel::CPU, true, Accel::GPU, true), caps);
    CHECK(!resolved.visionBackend.has_value());
    CHECK(!resolved.audioBackend.has_value());
  }

  TEST_CASE("vision model, vision requested, GPU: visionBackend = GPU") {
    auto caps = makeCaps(true, false);
    auto resolved = ck::resolveBackends(
        makeConfig(Accel::CPU, true, Accel::GPU, false), caps);
    REQUIRE(resolved.visionBackend.has_value());
    CHECK(resolved.visionBackend.value() == Backend::GPU);
    CHECK(!resolved.audioBackend.has_value());
  }

  TEST_CASE("vision model, vision not requested: visionBackend nullopt") {
    auto caps = makeCaps(true, false);
    auto resolved = ck::resolveBackends(
        makeConfig(Accel::CPU, false, Accel::GPU, false), caps);
    CHECK(!resolved.visionBackend.has_value());
  }

  TEST_CASE("audio model, audio requested: audioBackend = CPU") {
    auto caps = makeCaps(false, true);
    auto resolved = ck::resolveBackends(
        makeConfig(Accel::CPU, false, Accel::CPU, true), caps);
    CHECK(!resolved.visionBackend.has_value());
    REQUIRE(resolved.audioBackend.has_value());
    CHECK(resolved.audioBackend.value() == Backend::CPU);
  }

  TEST_CASE("GPU text with allowFallback: chain is [GPU, CPU]") {
    auto caps = makeCaps(false, false);
    auto resolved = ck::resolveBackends(
        makeConfig(Accel::GPU, false, Accel::GPU, false, /*fallback=*/true), caps);
    REQUIRE(resolved.textChain.size() == 2);
    CHECK(resolved.textChain[0] == Backend::GPU);
    CHECK(resolved.textChain[1] == Backend::CPU);
  }

  TEST_CASE("CPU text with allowFallback: chain is [CPU] only") {
    auto caps = makeCaps(false, false);
    auto resolved = ck::resolveBackends(
        makeConfig(Accel::CPU, false, Accel::CPU, false, /*fallback=*/true), caps);
    CHECK(resolved.textChain.size() == 1);
    CHECK(resolved.textChain[0] == Backend::CPU);
  }

  TEST_CASE("GPU text without allowFallback: chain is [GPU] only") {
    auto caps = makeCaps(false, false);
    auto resolved = ck::resolveBackends(
        makeConfig(Accel::GPU, false, Accel::GPU, false, /*fallback=*/false), caps);
    CHECK(resolved.textChain.size() == 1);
    CHECK(resolved.textChain[0] == Backend::GPU);
  }

#if defined(__APPLE__) && !(defined(TARGET_OS_OSX) && TARGET_OS_OSX)
  // iOS: Metal prebuilt broken for third-party apps; resolveBackends zeroes visionBackend.
  TEST_CASE("iOS: vision backend always nullopt regardless of config") {
    auto caps = makeCaps(true, false);
    auto resolved = ck::resolveBackends(
        makeConfig(Accel::GPU, true, Accel::GPU, false), caps);
    CHECK(!resolved.visionBackend.has_value());
  }

  TEST_CASE("iOS: audio unaffected by iOS vision disable") {
    auto caps = makeCaps(false, true);
    auto resolved = ck::resolveBackends(
        makeConfig(Accel::CPU, false, Accel::CPU, true), caps);
    CHECK(!resolved.visionBackend.has_value());
    REQUIRE(resolved.audioBackend.has_value());
    CHECK(resolved.audioBackend.value() == Backend::CPU);
  }
#endif

#if defined(__APPLE__) && defined(TARGET_OS_OSX) && TARGET_OS_OSX
  // macOS has no Qualcomm/MediaTek NPU; resolveBackends replaces NPU with GPU.
  TEST_CASE("NPU with allowFallback on macOS: chain is [GPU, CPU] (no NPU)") {
    auto caps = makeCaps(false, false);
    auto resolved = ck::resolveBackends(
        makeConfig(Accel::NPU, false, Accel::CPU, false, /*fallback=*/true), caps);
    REQUIRE(resolved.textChain.size() == 2);
    CHECK(resolved.textChain[0] == Backend::GPU);
    CHECK(resolved.textChain[1] == Backend::CPU);
  }

  TEST_CASE("NPU without allowFallback on macOS: chain is [GPU] only (no NPU)") {
    auto caps = makeCaps(false, false);
    auto resolved = ck::resolveBackends(
        makeConfig(Accel::NPU, false, Accel::CPU, false, /*fallback=*/false), caps);
    CHECK(resolved.textChain.size() == 1);
    CHECK(resolved.textChain[0] == Backend::GPU);
  }
#else
  TEST_CASE("NPU with allowFallback: chain is [NPU, GPU, CPU]") {
    auto caps = makeCaps(false, false);
    auto resolved = ck::resolveBackends(
        makeConfig(Accel::NPU, false, Accel::CPU, false, /*fallback=*/true), caps);
    REQUIRE(resolved.textChain.size() == 3);
    CHECK(resolved.textChain[0] == Backend::NPU);
    CHECK(resolved.textChain[1] == Backend::GPU);
    CHECK(resolved.textChain[2] == Backend::CPU);
  }

  TEST_CASE("NPU without allowFallback: chain is [NPU] only") {
    auto caps = makeCaps(false, false);
    auto resolved = ck::resolveBackends(
        makeConfig(Accel::NPU, false, Accel::CPU, false, /*fallback=*/false), caps);
    CHECK(resolved.textChain.size() == 1);
    CHECK(resolved.textChain[0] == Backend::NPU);
  }
#endif

#if defined(__APPLE__) || defined(__ANDROID__) || defined(_WIN32)
  TEST_CASE("AUTO on GPU-preferred platforms: textChain starts with GPU") {
    auto caps = makeCaps(false, false);
    auto resolved = ck::resolveBackends(
        makeConfig(Accel::AUTO, false, Accel::CPU, false, /*fallback=*/true), caps);
    REQUIRE(resolved.textChain.size() == 2);
    CHECK(resolved.textChain[0] == Backend::GPU);
    CHECK(resolved.textChain[1] == Backend::CPU);
  }
#else
  TEST_CASE("AUTO on CPU-default platforms: textChain is [CPU]") {
    auto caps = makeCaps(false, false);
    auto resolved = ck::resolveBackends(
        makeConfig(Accel::AUTO, false, Accel::CPU, false, /*fallback=*/true), caps);
    CHECK(resolved.textChain.size() == 1);
    CHECK(resolved.textChain[0] == Backend::CPU);
  }
#endif

  TEST_CASE("ModelCapabilities zero-initialized by default") {
    ck::ModelCapabilities caps;
    CHECK(!caps.hasVision);
    CHECK(!caps.hasAudio);
    CHECK(caps.contextWindowTokens == 0);
  }

  TEST_CASE("contextWindowTokens preserved in capabilities") {
    auto caps = makeCaps(true, true, 2048);
    CHECK(caps.contextWindowTokens == 2048);
  }
}

#endif  // CK_WITH_LITERTLM
