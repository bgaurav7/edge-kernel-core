#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>

#ifdef CK_WITH_LITERTLM
#include "runtime/engine/engine_settings.h"
#endif

namespace cortexkernel::litertlm {

std::string base64Encode(const std::vector<uint8_t>& bytes);
std::string urlToPath(const std::string& url);

#ifdef CK_WITH_LITERTLM
::litert::lm::Backend toBackend(
    com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator accelerator);

// Boost-style hash combiner. Uses the 64-bit Knuth golden-ratio constant so
// it distributes well on both 32-bit and 64-bit size_t targets.
inline void mixHash(std::size_t& h, std::size_t v) noexcept {
  static constexpr std::size_t kPhi = 0x9e3779b97f4a7c15ULL;
  h ^= v + kPhi + (h << 6) + (h >> 2);
}
#endif

}  // namespace cortexkernel::litertlm
