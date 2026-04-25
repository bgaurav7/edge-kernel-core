#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <com/cortexswarm/cortexkernel/ai/litert/LiteRtSettings.h>

#ifdef CORTEX_WITH_LITERT_LM
#include "runtime/engine/engine_settings.h"
#endif

namespace cortexkernel::litert {

std::string base64Encode(const std::vector<uint8_t>& bytes);
std::string urlToPath(const std::string& url);

#ifdef CORTEX_WITH_LITERT_LM
litert::lm::Backend toBackend(
    com::cortexswarm::cortexkernel::ai::litert::LiteRtAccelerator accelerator);
#endif

}  // namespace cortexkernel::litert
