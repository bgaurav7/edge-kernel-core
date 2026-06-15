#pragma once

#include <chrono>
#include <string>
#include "../host/RuntimeHost.h"
#include "ResourceGovernor.h"
#include "../governance/MemoryBudgetManager.h"
#include "../telemetry/TelemetryManager.h"
#include "../telemetry/RuntimeTelemetryIds.h"
#include "../telemetry/RuntimeTelemetryIds.h"

namespace cortexkernel::ai::runtime {

/**
 * RuntimeMemoryReporter: Encapsulates telemetry and memory reporting calls.
 * Hides RuntimeHost singleton and provides a clean interface for backends.
 */
class RuntimeMemoryReporter {
 public:
  static void trackModelWeights(const std::string& model_path, size_t bytes, bool allocation) {
    if (allocation) {
      RuntimeHost::instance().governor().memory().trackAllocation(
          MemoryCategory::MODEL_WEIGHTS, bytes);
    } else {
      RuntimeHost::instance().governor().memory().trackDeallocation(
          MemoryCategory::MODEL_WEIGHTS, bytes);
    }
  }

  static void trackKvCache(size_t bytes, bool allocation) {
    if (allocation) {
      RuntimeHost::instance().governor().memory().trackAllocation(
          MemoryCategory::KV_CACHE, bytes);
    } else {
      RuntimeHost::instance().governor().memory().trackDeallocation(
          MemoryCategory::KV_CACHE, bytes);
    }
  }

  static void trackMultimodalBuffers(size_t bytes, bool allocation) {
    if (allocation) {
      RuntimeHost::instance().governor().memory().trackAllocation(
          MemoryCategory::MULTIMODAL_BUFFERS, bytes);
    } else {
      RuntimeHost::instance().governor().memory().trackDeallocation(
          MemoryCategory::MULTIMODAL_BUFFERS, bytes);
    }
  }

  static void recordModelReuse(bool hit) {
    if (hit) {
      RuntimeHost::instance().telemetry().record_counter(
          telemetry::metric::kModelReuseHit);
    } else {
      RuntimeHost::instance().telemetry().record_counter(
          telemetry::metric::kModelReuseMiss);
    }
  }

  static void recordModelResidency(std::chrono::milliseconds ms) {
    RuntimeHost::instance().telemetry().record_gauge(
        telemetry::metric::kModelResidencyMs,
        static_cast<double>(ms.count()));
  }
};

}  // namespace cortexkernel::ai::runtime
