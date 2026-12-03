#include "LiteRtLmUtils.h"

#include <algorithm>
#include <filesystem>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;

std::string urlToPath(const std::string& url) {
  constexpr const char* kPrefix = "file://";
  if (url.rfind(kPrefix, 0) == 0) {
    return url.substr(7);
  }
  return url;
}

std::size_t getModelFileSize(const std::string& model_path) {
  std::error_code ec;
  const auto size = std::filesystem::file_size(model_path, ec);
  return ec ? 0 : static_cast<std::size_t>(size);
}

#ifdef EDGEKERNEL_WITH_LITERTLM
::litert::lm::Backend toBackend(ai::AiAccelerator accelerator) {
  using ai::AiAccelerator;
  switch (accelerator) {
    case AiAccelerator::CPU:
      return ::litert::lm::Backend::CPU;
    case AiAccelerator::NPU:
      return ::litert::lm::Backend::NPU;
    case AiAccelerator::GPU:
      // Always pass GPU through to the runtime — EnginePool falls back to CPU
      // via allowFallback when the GPU accelerator is unavailable (broken
      // prebuilt, missing .dylib/.so/.dll, or no OpenCL driver).
      // Platform notes:
      //   macOS  — Metal (libLiteRtMetalAccelerator.dylib, reliable)
      //   Android — OpenCL via ML Drift (Adreno native)
      //   Windows — OpenCL (driver-dependent; CPU sampler workaround internal)
      //   iOS     — Metal code path exists; prebuilt .dylib broken for
      //   third-party
      //             (allowFallback recovers to CPU automatically)
      //   Linux   — OpenCL if driver present (allowFallback recovers to CPU)
      return ::litert::lm::Backend::GPU;
    case AiAccelerator::AUTO:
      // Pick the best available backend for the platform automatically.
      // Engine creation failure (missing driver/lib) triggers CPU fallback
      // via allowFallback — no manual override needed here.
#if defined(__APPLE__) || defined(__ANDROID__) || defined(_WIN32)
      // Apple (macOS + iOS): Metal. Android: OpenCL. Windows: OpenCL.
      // allowFallback recovers to CPU if the accelerator lib is absent.
      return ::litert::lm::Backend::GPU;
#else
      // Linux + Embedded: GPU not uniformly available — default to CPU.
      return ::litert::lm::Backend::CPU;
#endif
  }
  return ::litert::lm::Backend::CPU;
}
#endif

}  // namespace edgekernel::litertlm
