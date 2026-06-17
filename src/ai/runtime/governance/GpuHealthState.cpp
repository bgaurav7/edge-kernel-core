#include "GpuHealthState.h"

#include <string_view>
#include <array>

namespace cortexkernel::ai::runtime {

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
    std::string_view{"GPU"},       // generic GPU keyword; checked last so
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

}  // namespace

void GpuHealthState::recordInferenceGpuFailure(const std::string& message) noexcept {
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

}  // namespace cortexkernel::ai::runtime
