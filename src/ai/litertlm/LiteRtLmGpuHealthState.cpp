#include "LiteRtLmGpuHealthState.h"

#ifdef LITEKERNEL_WITH_LITERTLM
#include "absl/log/absl_log.h"
#if defined(__ANDROID__)
#include <android/log.h>
#include <sys/system_properties.h>
#endif
#include <cstring>
#include <mutex>
#endif

namespace litekernel::litertlm {

namespace {

#if defined(LITEKERNEL_WITH_LITERTLM) && defined(__ANDROID__)
bool detectAndroidGpuIncompatibleEnvironment() {
  auto propertyContains = [](const char* name, const char* needle) {
    char value[PROP_VALUE_MAX] = {};
    if (__system_property_get(name, value) <= 0) return false;
    return std::strstr(value, needle) != nullptr;
  };
  if (propertyContains("ro.kernel.qemu", "1")) return true;
  if (propertyContains("ro.boot.qemu", "1")) return true;
  if (propertyContains("ro.hardware", "goldfish")) return true;
  if (propertyContains("ro.hardware", "ranchu")) return true;
  if (propertyContains("ro.product.model", "sdk_gphone")) return true;
  if (propertyContains("ro.product.model", "Emulator")) return true;
  char fingerprint[PROP_VALUE_MAX] = {};
  if (__system_property_get("ro.build.fingerprint", fingerprint) > 0) {
    if (std::strncmp(fingerprint, "generic", 7) == 0) return true;
    if (std::strncmp(fingerprint, "unknown", 7) == 0) return true;
    if (std::strstr(fingerprint, "generic_arm64") != nullptr) return true;
    if (std::strstr(fingerprint, "sdk_gphone") != nullptr) return true;
  }
  return false;
}
#endif

}  // namespace

GpuHealthState& processGpuHealthState() noexcept {
  static GpuHealthState instance;
  return instance;
}

void GpuHealthState::recordInferenceGpuFailure(
    const std::string& message) noexcept {
#ifdef LITEKERNEL_WITH_LITERTLM
#if defined(__ANDROID__)
  if (androidGpuPoisoned.load(std::memory_order_acquire)) return;
  const bool samplerTensorFailure =
      message.find("top_p_cpu_sampler") != std::string::npos ||
      message.find("litert_tensor_buffer") != std::string::npos;
  if (!samplerTensorFailure) return;
  androidGpuPoisoned.store(true, std::memory_order_release);
  ABSL_LOG(WARNING) << "[LiteKernel] GPU inference failed during sampling "
                       "(tensor buffer / top-p). GPU/NPU disabled for this "
                       "process — recreate the engine connector to use CPU.";
#else
  (void)message;
#endif
#else
  (void)message;
#endif
}

bool isAndroidGpuIncompatibleEnvironment() noexcept {
#if defined(LITEKERNEL_WITH_LITERTLM) && defined(__ANDROID__)
  return detectAndroidGpuIncompatibleEnvironment();
#else
  return false;
#endif
}

void ensureAndroidGpuEnvironmentCheckRan(GpuHealthState& health) {
#ifdef LITEKERNEL_WITH_LITERTLM
#if defined(__ANDROID__)
  static std::once_flag sOnce;
  std::call_once(sOnce, [&health] {
    if (!detectAndroidGpuIncompatibleEnvironment()) return;
    health.androidGpuPoisoned.store(true, std::memory_order_release);
    ABSL_LOG(WARNING) << "[LiteKernel] Android emulator or GPU-incompatible "
                         "environment detected — GPU/NPU backends disabled for "
                         "this process; using CPU text-only (no vision/MTP).";
    __android_log_print(ANDROID_LOG_WARN, "LiteKernel",
                        "Emulator/GPU-incompatible environment: CPU text-only");
  });
#else
  (void)health;
#endif
#else
  (void)health;
#endif
}

}  // namespace litekernel::litertlm
