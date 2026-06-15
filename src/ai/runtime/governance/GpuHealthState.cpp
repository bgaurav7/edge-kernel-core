#include "GpuHealthState.h"

namespace cortexkernel::ai::runtime {

GpuHealthState& processGpuHealthState() noexcept {
  static GpuHealthState state;
  return state;
}

void GpuHealthState::recordInferenceGpuFailure(const std::string& message) noexcept {
  // Simplistic matching: if message contains GPU/Metal/OpenCL errors.
  if (message.find("GPU") != std::string::npos || 
      message.find("Metal") != std::string::npos ||
      message.find("OpenCL") != std::string::npos) {
    androidGpuPoisoned.store(true, std::memory_order_release);
    iosPoisoned.store(true, std::memory_order_release);
  }
}

}  // namespace cortexkernel::ai::runtime
