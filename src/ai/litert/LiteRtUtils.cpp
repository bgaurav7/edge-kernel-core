#include "LiteRtUtils.h"

#include <algorithm>

namespace cortexkernel::litert {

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

#ifdef CK_WITH_LITERT
::litert::lm::Backend toBackend(
    com::cortexswarm::cortexkernel::ai::litert::LiteRtAccelerator accelerator) {
  using com::cortexswarm::cortexkernel::ai::litert::LiteRtAccelerator;
  if (accelerator == LiteRtAccelerator::CPU) {
    return ::litert::lm::Backend::CPU;
  }
  if (accelerator == LiteRtAccelerator::NPU) {
    return ::litert::lm::Backend::NPU;
  }
  if (accelerator == LiteRtAccelerator::GPU) {
    return ::litert::lm::Backend::GPU;
  }
  // AUTO: prefer CPU so hosts without a working LiteRT GPU delegate (common on
  // macOS dev) do not fail EngineFactory::CreateDefault / compiled-model init.
  return ::litert::lm::Backend::CPU;
}
#endif

}  // namespace cortexkernel::litert
