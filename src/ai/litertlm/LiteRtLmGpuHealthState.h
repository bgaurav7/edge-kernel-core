#pragma once

#ifdef CK_WITH_LITERTLM
#include <atomic>

namespace cortexkernel::litertlm {

// Injectable GPU health state.  Production code uses processGpuHealthState()
// which returns a process-wide singleton.  Test code creates local instances
// and injects them into LiteRtLmEnginePool to prevent cross-test contamination
// from process-wide poison flags.
//
// Thread safety: all fields are std::atomic and safe to read/write from any
// thread without holding the pool mutex.
struct GpuHealthState {
  // iOS: set when SIGSEGV/SIGBUS recovery leaves the Metal GPU context dirty.
  // Once set, GPU and AUTO backends are permanently downgraded to CPU for
  // this process lifetime (Metal context cannot be recovered without restart).
  std::atomic<bool> iosPoisoned{false};

  // macOS: set when preCheckGpuDylibArch detects a wrong-arch GPU dylib.
  // Once set, GPU and AUTO vision backends are permanently downgraded to CPU
  // (installing the correct dylib requires a restart).
  std::atomic<bool> macosArchPoisoned{false};

  // Returns true if any GPU path is known-bad for this process.
  bool isGpuPoisoned() const noexcept {
    return iosPoisoned.load(std::memory_order_acquire) ||
           macosArchPoisoned.load(std::memory_order_acquire);
  }

  // Resets all poison flags.  ONLY for test isolation — see PRODUCTION WARNING
  // in EngineConfig::probeMultimodalOnInit.  Calling this in production code
  // causes repeated SIGSEGV crashes on affected devices.
  void resetForTest() noexcept {
    iosPoisoned.store(false, std::memory_order_release);
    macosArchPoisoned.store(false, std::memory_order_release);
  }
};

// Returns the process-wide GpuHealthState singleton.
// All LiteRtLmEnginePool instances use this unless a custom state is injected
// via the healthState parameter in the pool constructor.
GpuHealthState& processGpuHealthState() noexcept;

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
