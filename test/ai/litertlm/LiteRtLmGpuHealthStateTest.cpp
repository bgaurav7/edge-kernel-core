#include <doctest/doctest.h>

#ifdef LITEKERNEL_WITH_LITERTLM

#include "LiteRtLmGpuHealthState.h"

namespace litertlm = ::litekernel::litertlm;

TEST_SUITE("LiteRtLmGpuHealthState") {
  TEST_CASE("isGpuPoisoned includes androidGpuPoisoned") {
    litertlm::GpuHealthState health;
    health.resetForTest();
    CHECK_FALSE(health.isGpuPoisoned());
    health.androidGpuPoisoned.store(true, std::memory_order_release);
    CHECK(health.isGpuPoisoned());
  }

  TEST_CASE("recordInferenceGpuFailure poisons on sampler tensor errors") {
    litertlm::GpuHealthState health;
    health.resetForTest();
    health.recordInferenceGpuFailure(
        "ERROR: [runtime/components/top_p_cpu_sampler.cc:128]");
#if defined(__ANDROID__)
    CHECK(health.androidGpuPoisoned.load(std::memory_order_acquire));
#else
    CHECK_FALSE(health.androidGpuPoisoned.load(std::memory_order_acquire));
#endif
  }

  TEST_CASE("recordInferenceGpuFailure ignores unrelated errors") {
    litertlm::GpuHealthState health;
    health.resetForTest();
    health.recordInferenceGpuFailure("model file not found");
    CHECK_FALSE(health.androidGpuPoisoned.load(std::memory_order_acquire));
  }

  TEST_CASE("resetForTest clears androidGpuPoisoned") {
    litertlm::GpuHealthState health;
    health.androidGpuPoisoned.store(true, std::memory_order_release);
    health.resetForTest();
    CHECK_FALSE(health.isGpuPoisoned());
  }
}

#endif  // LITEKERNEL_WITH_LITERTLM
