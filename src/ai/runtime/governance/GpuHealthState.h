#pragma once

#include <atomic>
#include <string>

namespace cortexkernel::ai::runtime {

/**
 * GpuHealthState: Tracks the health of device GPU/NPU backends.
 * Once a backend is "poisoned" (fails critically), the runtime steers
 * future inference to safer alternatives (e.g. CPU).
 */
struct GpuHealthState {
  // iOS: Metal context dirty after crash.
  std::atomic<bool> iosPoisoned{false};

  // macOS: Wrong-architecture GPU dylib.
  std::atomic<bool> macosArchPoisoned{false};

  // Android: Emulator or driver incompatibility detected.
  std::atomic<bool> androidGpuPoisoned{false};

  bool isGpuPoisoned() const noexcept {
    return iosPoisoned.load(std::memory_order_acquire) ||
           macosArchPoisoned.load(std::memory_order_acquire) ||
           androidGpuPoisoned.load(std::memory_order_acquire);
  }

  void resetForTest() noexcept {
    iosPoisoned.store(false, std::memory_order_release);
    macosArchPoisoned.store(false, std::memory_order_release);
    androidGpuPoisoned.store(false, std::memory_order_release);
  }

  // Marks androidGpuPoisoned when the device cannot run GPU inference reliably
  // (e.g. AVD/emulator). Called once during RuntimeHost::initialize().
  void probePlatformGpuEnvironment() noexcept;

  void recordInferenceGpuFailure(const std::string& message) noexcept;
};

}  // namespace cortexkernel::ai::runtime
