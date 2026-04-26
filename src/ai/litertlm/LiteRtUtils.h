#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtSettings.h>

#ifdef CK_WITH_LITERT
#include "runtime/engine/engine_settings.h"
#endif

namespace cortexkernel::litertlm {

std::string base64Encode(const std::vector<uint8_t>& bytes);
std::string urlToPath(const std::string& url);

#ifdef CK_WITH_LITERT
::litert::lm::Backend toBackend(
    com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator accelerator);
#endif

}  // namespace cortexkernel::litertlm
