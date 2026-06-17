#include "LiteRtLmBackendAdapter.h"

#ifdef CK_WITH_LITERTLM
#include "LiteRtLmEngine.h"
#include "LiteRtLmChatSession.h"
#include "LiteRtLmUtils.h"
#include "LiteRtLmBackendResolver.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "LiteRtLmEngineConfigJson.h"
#include "absl/log/log.h"
#include "runtime/components/model_resources.h"
#include "runtime/engine/engine_factory.h"
#include "runtime/engine/engine_settings.h"

namespace cortexkernel::litertlm {

namespace {

using ::litert::lm::Backend;

absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> createVendorEngine(
    const std::string& modelPath, Backend text_backend,
    std::optional<Backend> vision_backend,
    std::optional<Backend> audio_backend) {
  auto assets = ::litert::lm::ModelAssets::Create(modelPath);
  if (!assets.ok()) return assets.status();
  auto settings = ::litert::lm::EngineSettings::CreateDefault(
      std::move(*assets), text_backend, vision_backend, audio_backend);
  if (!settings.ok()) return settings.status();
  return ::litert::lm::EngineFactory::CreateDefault(std::move(*settings));
}

struct ModalityTier {
  EngineCreationTier tier;
  std::optional<Backend> vision_backend;
  std::optional<Backend> audio_backend;
};

std::vector<ModalityTier> modalityTiers(const EngineConfig& config,
                                        const ResolvedBackends& resolved) {
  std::vector<ModalityTier> tiers;
  tiers.push_back(
      {EngineCreationTier::REQUESTED, resolved.visionBackend, resolved.audioBackend});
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

LiteRtLmBackendAdapter::LiteRtLmBackendAdapter()
    : pool_(LiteRtLmBackendAdapter::loadEngine) {}

std::shared_ptr<LiteRtLmEngine> LiteRtLmBackendAdapter::loadEngine(
    const std::string& modelPath,
    const cortexkernel::ai::runtime::RuntimeRequest& request) {
  EngineConfig config = deserializeEngineConfig(request.backend_config_json);
  if (config.modelPath.empty()) config.modelPath = modelPath;

  auto model_caps = detectModelCapabilities(modelPath);
  auto resolved = resolveBackends(config, model_caps);
  auto& health = ::cortexkernel::ai::runtime::RuntimeHost::instance().gpuHealth();

  std::unique_ptr<::litert::lm::Engine> vendor_engine;
  EngineCreationTier final_tier = EngineCreationTier::REQUESTED;
  bool vision_ok = false;
  bool audio_ok = false;

  const auto tiers = modalityTiers(config, resolved);

  for (size_t i = 0; i < resolved.textChain.size(); ++i) {
    const auto text_backend = resolved.textChain[i];
    if (text_backend != Backend::CPU && health.isGpuPoisoned()) {
      ABSL_LOG(INFO) << "[LiteRtLmAdapter] Skipping poisoned backend: "
                     << static_cast<int>(text_backend);
      continue;
    }
    for (const auto& tier : tiers) {
      auto res = createVendorEngine(modelPath, text_backend,
                                    tier.vision_backend, tier.audio_backend);
      if (!res.ok()) {
        ABSL_LOG(WARNING) << "[LiteRtLmAdapter] Engine creation failed (text="
                          << static_cast<int>(text_backend) << ", tier="
                          << static_cast<int>(tier.tier)
                          << "): " << res.status().message();
        if (text_backend != Backend::CPU)
          health.recordInferenceGpuFailure(std::string(res.status().message()));
        continue;
      }
      vendor_engine = std::move(*res);
      vision_ok = config.enableVision && model_caps.hasVision &&
                  tier.vision_backend.has_value();
      audio_ok = config.enableAudio && model_caps.hasAudio &&
                 tier.audio_backend.has_value();
      final_tier = (i == 0) ? tier.tier : EngineCreationTier::CPU;
      break;
    }
    if (vendor_engine) break;
  }

  if (!vendor_engine) return nullptr;

  return std::make_shared<LiteRtLmEngine>(
      config, std::move(vendor_engine), model_caps, vision_ok, audio_ok,
      final_tier);
}

std::shared_ptr<cortexkernel::ai::runtime::IBackendSession>
LiteRtLmBackendAdapter::createSession(
    const std::string& modelPath,
    const cortexkernel::ai::runtime::RuntimeRequest& request) {
  auto engine = pool_.acquireEngine(modelPath, request);
  if (!engine) return nullptr;
  return std::make_shared<LiteRtLmChatSession>(std::move(engine));
}

size_t LiteRtLmBackendAdapter::loadedModelCount() const {
  return pool_.loadedEngineCount();
}

void LiteRtLmBackendAdapter::setIdleTimeoutHint(const std::string& modelPath,
                                                int seconds) {
  pool_.setIdleTimeoutHint(modelPath, seconds);
}

}  // namespace cortexkernel::litertlm

#else  // !CK_WITH_LITERTLM

namespace cortexkernel::litertlm {

LiteRtLmBackendAdapter::LiteRtLmBackendAdapter()
    : pool_([](const std::string&,
               const cortexkernel::ai::runtime::RuntimeRequest&) {
        return nullptr;
      }) {}

std::shared_ptr<LiteRtLmEngine> LiteRtLmBackendAdapter::loadEngine(
    const std::string&, const cortexkernel::ai::runtime::RuntimeRequest&) {
  return nullptr;
}

std::shared_ptr<cortexkernel::ai::runtime::IBackendSession>
LiteRtLmBackendAdapter::createSession(
    const std::string&, const cortexkernel::ai::runtime::RuntimeRequest&) {
  return nullptr;
}

size_t LiteRtLmBackendAdapter::loadedModelCount() const { return 0; }

void LiteRtLmBackendAdapter::setIdleTimeoutHint(const std::string&, int) {}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
