#include "LiteRtLmEngineFallback.h"

#ifdef EDGEKERNEL_WITH_LITERTLM
#include <vector>

#include "absl/log/absl_log.h"

namespace edgekernel::litertlm {

namespace {

using ::litert::lm::Backend;

struct ModalityTier {
  EngineCreationTier tier;
  std::optional<Backend> vision_backend;
  std::optional<Backend> audio_backend;
};

std::vector<ModalityTier> modalityTiers(const EngineConfig& config,
                                        const ResolvedBackends& resolved) {
  std::vector<ModalityTier> tiers;
  tiers.push_back({EngineCreationTier::REQUESTED, resolved.visionBackend,
                   resolved.audioBackend});
  if (!config.allowModalityFallback) return tiers;
  if (resolved.visionBackend || resolved.audioBackend) {
    tiers.push_back(
        {EngineCreationTier::CPU_MODALITIES,
         resolved.visionBackend ? std::optional(Backend::CPU) : std::nullopt,
         resolved.audioBackend ? std::optional(Backend::CPU) : std::nullopt});
  }
  tiers.push_back({EngineCreationTier::TEXT_ONLY, std::nullopt, std::nullopt});
  return tiers;
}

}  // namespace

std::optional<FallbackOutcome> createWithFallback(
    const EngineConfig& config, const ModelCapabilities& capabilities,
    const ResolvedBackends& resolved,
    ::edgekernel::ai::runtime::GpuHealthState& health,
    const EngineAttempt& attempt) {
  const auto tiers = modalityTiers(config, resolved);

  for (size_t i = 0; i < resolved.textChain.size(); ++i) {
    const auto text_backend = resolved.textChain[i];
    if (text_backend != Backend::CPU && health.isGpuPoisoned()) {
      ABSL_LOG(INFO) << "[LiteRtLmAdapter] Skipping poisoned backend: "
                     << static_cast<int>(text_backend);
      continue;
    }
    for (const auto& tier : tiers) {
      const absl::Status status =
          attempt(text_backend, tier.vision_backend, tier.audio_backend);
      if (!status.ok()) {
        ABSL_LOG(WARNING) << "[LiteRtLmAdapter] Engine creation failed (text="
                          << static_cast<int>(text_backend)
                          << ", tier=" << static_cast<int>(tier.tier)
                          << "): " << status.message();
        if (text_backend != Backend::CPU)
          health.recordInferenceGpuFailure(std::string(status.message()));
        continue;
      }
      return FallbackOutcome{(i == 0) ? tier.tier : EngineCreationTier::CPU,
                             config.enableVision && capabilities.hasVision &&
                                 tier.vision_backend.has_value(),
                             config.enableAudio && capabilities.hasAudio &&
                                 tier.audio_backend.has_value()};
    }
  }
  return std::nullopt;
}

}  // namespace edgekernel::litertlm
#endif
