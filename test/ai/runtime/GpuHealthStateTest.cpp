#include <doctest/doctest.h>

#include "ai/runtime/governance/GpuHealthState.h"

namespace runtime = ::edgekernel::ai::runtime;

TEST_SUITE("ai::runtime::GpuHealthState") {
  TEST_CASE("isGpuPoisoned includes androidGpuPoisoned") {
    runtime::GpuHealthState health;
    health.resetForTest();
    CHECK_FALSE(health.isGpuPoisoned());
    health.androidGpuPoisoned.store(true, std::memory_order_release);
    CHECK(health.isGpuPoisoned());
  }

  TEST_CASE("recordInferenceGpuFailure poisons on GPU errors") {
    runtime::GpuHealthState health;
    health.resetForTest();
    health.recordInferenceGpuFailure("Some GPU error occurred");
    CHECK(health.isGpuPoisoned());
  }

  TEST_CASE("recordInferenceGpuFailure ignores unrelated errors") {
    runtime::GpuHealthState health;
    health.resetForTest();
    health.recordInferenceGpuFailure("model file not found");
    CHECK_FALSE(health.isGpuPoisoned());
  }

  TEST_CASE(
      "recordInferenceGpuFailure poisons on tensor buffer decode errors") {
    runtime::GpuHealthState health;
    health.resetForTest();
    health.recordInferenceGpuFailure(
        "ERROR: [runtime/components/top_p_cpu_sampler.cc:128]");
    CHECK(health.isGpuPoisoned());
  }

  TEST_CASE("resetForTest clears flags") {
    runtime::GpuHealthState health;
    health.androidGpuPoisoned.store(true, std::memory_order_release);
    health.resetForTest();
    CHECK_FALSE(health.isGpuPoisoned());
  }
}
