#pragma once

#ifdef EDGEKERNEL_WITH_LITERTLM
#include <functional>
#include <optional>

#include "LiteRtLmBackendResolver.h"
#include "LiteRtLmEngineConfig.h"
#include "LiteRtLmModelCapabilities.h"
#include "absl/status/status.h"
#include "ai/runtime/governance/GpuHealthState.h"

namespace edgekernel::litertlm {

// Creates a vendor engine for one combination of backends. The caller keeps the
// engine; only the status comes back here.
using EngineAttempt = std::function<absl::Status(
    ::litert::lm::Backend text,
    std::optional<::litert::lm::Backend> vision,
    std::optional<::litert::lm::Backend> audio)>;

struct FallbackOutcome {
  EngineCreationTier tier;
  bool vision_available;
  bool audio_available;
};

// Tries each text backend with the requested modalities, then CPU modalities,
// then text only (the last two only when allowModalityFallback is set).
// Skips GPU backends once the GPU is marked unhealthy, and marks it when a GPU
// attempt fails. Returns nothing when every attempt fails.
std::optional<FallbackOutcome> createWithFallback(
    const EngineConfig& config, const ModelCapabilities& capabilities,
    const ResolvedBackends& resolved,
    ::edgekernel::ai::runtime::GpuHealthState& health,
    const EngineAttempt& attempt);

}  // namespace edgekernel::litertlm
#endif
