#pragma once

#include <atomic>
#include <string>

namespace cortexkernel::litertlm {

// Injectable GPU health state.  Production code uses processGpuHealthState()
// which returns a process-wide singleton.  Test code creates local instances
// and injects them into LiteRtLmEnginePool to prevent cross-test contamination
// from process-wide poison flags.
//
// Thread safety: all fields are std::atomic and safe to read/write from any
// thread without holding the pool mutex.
//
// Always compiled (including CK_WITH_LITERTLM=OFF stubs) so shared sources such
// as LiteRtLmTextGeneration::errorResult can record failures without #ifdefs.
// TODO(runtime-extraction): Extract to cortexkernel::core::ai::runtime::GpuHealthState
// ADR: cortexkernel/docs/adrs/001-runtime-extraction.md
// Owner: runtime (telemetry/backend resolver)
// Device health tracking is a runtime concern used to route inference to healthy backends.
struct GpuHealthState {
  // iOS: set when SIGSEGV/SIGBUS recovery leaves the Metal GPU context dirty.
  // Once set, GPU and AUTO backends are permanently downgraded to CPU for
  // this process lifetime (Metal context cannot be recovered without restart).
  std::atomic<bool> iosPoisoned{false};

  // macOS: set when preCheckGpuDylibArch detects a wrong-arch GPU dylib.
  // Once set, GPU and AUTO vision backends are permanently downgraded to CPU
  // (installing the correct dylib requires a restart).
  std::atomic<bool> macosArchPoisoned{false};

  // Android: AVD / QEMU or WebGPU-without-OpenCL environments where GPU engine
  // creation succeeds (SwiftShader) but CPU top-p sampling cannot read GPU
  // logits (top_p_cpu_sampler / litert_tensor_buffer). Set at pool init from
  // system properties, or reactively on the first matching inference error.
  std::atomic<bool> androidGpuPoisoned{false};

  // Returns true if any GPU path is known-bad for this process.
  bool isGpuPoisoned() const noexcept {
    return iosPoisoned.load(std::memory_order_acquire) ||
           macosArchPoisoned.load(std::memory_order_acquire) ||
           androidGpuPoisoned.load(std::memory_order_acquire);
  }

  // Resets all poison flags.  ONLY for test isolation — see PRODUCTION WARNING
  // in EngineConfig::probeMultimodalOnInit.  Calling this in production code
  // causes repeated SIGSEGV crashes on affected devices.
  void resetForTest() noexcept {
    iosPoisoned.store(false, std::memory_order_release);
    macosArchPoisoned.store(false, std::memory_order_release);
    androidGpuPoisoned.store(false, std::memory_order_release);
  }

  // If message indicates GPU/sampler tensor-buffer failure, poison Android GPU
  // for the remainder of this process (subsequent engine keys use CPU).
  void recordInferenceGpuFailure(const std::string& message) noexcept;
};

// Returns the process-wide GpuHealthState singleton.
// All LiteRtLmEnginePool instances use this unless a custom state is injected
// via the healthState parameter in the pool constructor.
GpuHealthState& processGpuHealthState() noexcept;

// Android: detect emulator / QEMU once per process (see androidGpuPoisoned).
void ensureAndroidGpuEnvironmentCheckRan(GpuHealthState& health);

// True on AVD/QEMU/generic fingerprint devices (testable on host via mocks).
bool isAndroidGpuIncompatibleEnvironment() noexcept;

}  // namespace cortexkernel::litertlm
