#pragma once

#include <cstddef>

namespace edgekernel::ai::runtime {

/**
 * DeviceConstraints: Runtime budget and capability limits derived from the
 * host device.  Set once at startup via
 * RuntimeHost::configureDeviceConstraints().
 *
 * Values of 0 / kDefaultMaxQueueDepth mean "use the built-in default".
 */
struct DeviceConstraints {
  enum class DeviceClass {
    LOW_END,    // ≤3 GB RAM, constrained NPU/GPU
    MID_RANGE,  // 4–6 GB RAM
    HIGH_END    // ≥8 GB RAM
  };

  // Total bytes the runtime may use for model weights + KV cache.
  // 0 = keep the MemoryBudgetManager's built-in default (1 GB) or the
  // device-class default set by configureDeviceConstraints().
  size_t memory_budget_bytes = 0;

  // Maximum number of requests allowed to wait in the scheduler queue.
  // 0 = keep ResourceGovernor's built-in default (10).
  int max_queue_depth = 0;

  DeviceClass device_class = DeviceClass::MID_RANGE;
};

}  // namespace edgekernel::ai::runtime
