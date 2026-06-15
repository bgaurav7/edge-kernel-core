#pragma once

#include <cortexkernel/core/ai/AiSettings.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#ifdef CK_WITH_LITERTLM
#include "runtime/engine/engine_settings.h"
#endif

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
std::string urlToPath(const std::string& url);
std::size_t getModelFileSize(const std::string& model_path);

#ifdef CK_WITH_LITERTLM
::litert::lm::Backend toBackend(ai::AiAccelerator accelerator);

// Boost-style hash combiner. Uses the 64-bit Knuth golden-ratio constant so
// it distributes well on both 32-bit and 64-bit size_t targets.
inline void mixHash(std::size_t& h, std::size_t v) noexcept {
  static constexpr std::size_t kPhi = 0x9e3779b97f4a7c15ULL;
  h ^= v + kPhi + (h << 6) + (h >> 2);
}
#endif

}  // namespace cortexkernel::litertlm
