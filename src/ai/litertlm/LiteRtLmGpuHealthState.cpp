#include "LiteRtLmGpuHealthState.h"

#ifdef CK_WITH_LITERTLM
#include "absl/log/absl_log.h"
#if defined(__ANDROID__)
#include <sys/system_properties.h>
#endif
#include <cstring>
#include <mutex>
#endif

namespace cortexkernel::litertlm {

GpuHealthState& processGpuHealthState() noexcept {
  static GpuHealthState instance;
  return instance;
}

void GpuHealthState::recordInferenceGpuFailure(const std::string& message) noexcept {
#ifdef CK_WITH_LITERTLM
#if defined(__ANDROID__)
  if (androidGpuPoisoned.load(std::memory_order_acquire)) return;
  const bool samplerTensorFailure =
      message.find("top_p_cpu_sampler") != std::string::npos ||
      message.find("litert_tensor_buffer") != std::string::npos;
  if (!samplerTensorFailure) return;
  androidGpuPoisoned.store(true, std::memory_order_release);
  ABSL_LOG(WARNING) << "[CortexKernel] GPU inference failed during sampling "
                       "(tensor buffer / top-p). GPU/NPU disabled for this "
                       "process — recreate the engine connector to use CPU.";
#else
  (void)message;
#endif
#else
  (void)message;
#endif
}

void ensureAndroidGpuEnvironmentCheckRan(GpuHealthState& health) {
#ifdef CK_WITH_LITERTLM
#if defined(__ANDROID__)
  static std::once_flag sOnce;
  std::call_once(sOnce, [&health] {
    auto propertyContains = [](const char* name, const char* needle) {
      char value[PROP_VALUE_MAX] = {};
      if (__system_property_get(name, value) <= 0) return false;
      return std::strstr(value, needle) != nullptr;
    };
    const bool incompatible = propertyContains("ro.kernel.qemu", "1") ||
                              propertyContains("ro.hardware", "goldfish") ||
                              propertyContains("ro.hardware", "ranchu");
    bool fingerprintGeneric = false;
    char fingerprint[PROP_VALUE_MAX] = {};
    if (__system_property_get("ro.build.fingerprint", fingerprint) > 0) {
      fingerprintGeneric =
          std::strncmp(fingerprint, "generic", 7) == 0 ||
          std::strncmp(fingerprint, "unknown", 7) == 0;
    }
    if (!incompatible && !fingerprintGeneric) return;
    health.androidGpuPoisoned.store(true, std::memory_order_release);
    ABSL_LOG(WARNING) << "[CortexKernel] Android emulator or GPU-incompatible "
                         "environment detected — GPU/NPU backends disabled for "
                         "this process; using CPU.";
  });
#else
  (void)health;
#endif
#else
  (void)health;
#endif
}

}  // namespace cortexkernel::litertlm
