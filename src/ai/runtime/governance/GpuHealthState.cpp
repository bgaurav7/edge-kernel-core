#include "GpuHealthState.h"

#include <array>
#include <string_view>

#if defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace edgekernel::ai::runtime {

namespace {

// Error substrings that indicate an iOS/Metal context has been poisoned.
constexpr std::array kIosPatterns = {
    std::string_view{"Metal"},
    std::string_view{"MTL"},
    std::string_view{"IOSurface"},
};

// Error substrings that indicate a macOS wrong-architecture GPU dylib issue.
constexpr std::array kMacosArchPatterns = {
    std::string_view{"wrong architecture"},
    std::string_view{"incompatible architecture"},
    std::string_view{"Mach-O"},
};

// Error substrings that indicate an Android GPU/driver failure (OpenCL,
// Vulkan, GLES, or generic GPU errors seen on Android drivers).
constexpr std::array kAndroidPatterns = {
    std::string_view{"OpenCL"},
    std::string_view{"Vulkan"},
    std::string_view{"EGL"},
    std::string_view{"GLES"},
    std::string_view{"top_p_cpu_sampler"},
    std::string_view{"litert_tensor_buffer"},
    std::string_view{"tensor_buffer"},
    std::string_view{"GPU"},  // generic GPU keyword; checked last so
                              // platform-specific terms take precedence
};

template <std::size_t N>
bool containsAny(const std::string& message,
                 const std::array<std::string_view, N>& patterns) noexcept {
  for (const auto& pattern : patterns) {
    if (message.find(pattern) != std::string::npos) return true;
  }
  return false;
}

#if defined(__ANDROID__)
bool androidGpuEnvironmentIncompatible() noexcept {
  char value[PROP_VALUE_MAX] = {};

  if (__system_property_get("ro.kernel.qemu", value) > 0 && value[0] == '1') {
    return true;
  }

  if (__system_property_get("ro.hardware", value) > 0) {
    const std::string_view hardware(value);
    if (hardware == "goldfish" || hardware == "ranchu") {
      return true;
    }
  }

  if (__system_property_get("ro.product.board", value) > 0) {
    const std::string_view board(value);
    if (board == "goldfish" || board == "ranchu") {
      return true;
    }
  }

  return false;
}
#endif

}  // namespace

void GpuHealthState::probePlatformGpuEnvironment() noexcept {
#if defined(__ANDROID__)
  if (androidGpuEnvironmentIncompatible()) {
    androidGpuPoisoned.store(true, std::memory_order_release);
  }
#endif
}

void GpuHealthState::recordInferenceGpuFailure(
    const std::string& message) noexcept {
  if (containsAny(message, kIosPatterns)) {
    iosPoisoned.store(true, std::memory_order_release);
  }
  if (containsAny(message, kMacosArchPatterns)) {
    macosArchPoisoned.store(true, std::memory_order_release);
  }
  if (containsAny(message, kAndroidPatterns)) {
    androidGpuPoisoned.store(true, std::memory_order_release);
  }
}

}  // namespace edgekernel::ai::runtime
