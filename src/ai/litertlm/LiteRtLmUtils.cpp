#include "LiteRtLmUtils.h"

#include <algorithm>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace cortexkernel::litertlm {

std::string base64Encode(const std::vector<uint8_t>& bytes) {
  static const char kTable[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  out.reserve(((bytes.size() + 2) / 3) * 4);

  size_t i = 0;
  while (i + 2 < bytes.size()) {
    const uint32_t v =
        (static_cast<uint32_t>(bytes[i]) << 16) |
        (static_cast<uint32_t>(bytes[i + 1]) << 8) |
        static_cast<uint32_t>(bytes[i + 2]);
    out.push_back(kTable[(v >> 18) & 0x3f]);
    out.push_back(kTable[(v >> 12) & 0x3f]);
    out.push_back(kTable[(v >> 6) & 0x3f]);
    out.push_back(kTable[v & 0x3f]);
    i += 3;
  }

  const size_t rem = bytes.size() - i;
  if (rem == 1) {
    const uint32_t v = static_cast<uint32_t>(bytes[i]) << 16;
    out.push_back(kTable[(v >> 18) & 0x3f]);
    out.push_back(kTable[(v >> 12) & 0x3f]);
    out.push_back('=');
    out.push_back('=');
  } else if (rem == 2) {
    const uint32_t v =
        (static_cast<uint32_t>(bytes[i]) << 16) |
        (static_cast<uint32_t>(bytes[i + 1]) << 8);
    out.push_back(kTable[(v >> 18) & 0x3f]);
    out.push_back(kTable[(v >> 12) & 0x3f]);
    out.push_back(kTable[(v >> 6) & 0x3f]);
    out.push_back('=');
  }

  return out;
}

std::string urlToPath(const std::string& url) {
  constexpr const char* kPrefix = "file://";
  if (url.rfind(kPrefix, 0) == 0) {
    return url.substr(7);
  }
  return url;
}

#ifdef CK_WITH_LITERTLM
::litert::lm::Backend toBackend(
    com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator accelerator) {
  using com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator;
  switch (accelerator) {
    case LiteRtLmAccelerator::CPU:
      return ::litert::lm::Backend::CPU;
    case LiteRtLmAccelerator::NPU:
      return ::litert::lm::Backend::NPU;
    case LiteRtLmAccelerator::GPU:
      // Always pass GPU through to the runtime — EnginePool falls back to CPU
      // via allowFallback when the GPU accelerator is unavailable (broken
      // prebuilt, missing .dylib/.so/.dll, or no OpenCL driver).
      // Platform notes:
      //   macOS  — Metal (libLiteRtMetalAccelerator.dylib, reliable)
      //   Android — OpenCL via ML Drift (Adreno native)
      //   Windows — OpenCL (driver-dependent; CPU sampler workaround internal)
      //   iOS     — Metal code path exists; prebuilt .dylib broken for third-party
      //             (allowFallback recovers to CPU automatically)
      //   Linux   — OpenCL if driver present (allowFallback recovers to CPU)
      return ::litert::lm::Backend::GPU;
    case LiteRtLmAccelerator::AUTO:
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

}  // namespace cortexkernel::litertlm
