#include "LiteRtLmBackendAdapter.h"

#ifdef EDGEKERNEL_WITH_LITERTLM
#include "LiteRtLmBackendResolver.h"
#include "LiteRtLmChatSession.h"
#include "LiteRtLmEngine.h"
#include "LiteRtLmEngineConfigJson.h"
#include "LiteRtLmEngineFallback.h"
#include "LiteRtLmUtils.h"
#include "absl/log/log.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "runtime/components/model_resources.h"
#include "runtime/engine/engine_factory.h"
#include "runtime/engine/engine_settings.h"

namespace edgekernel::litertlm {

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

}  // namespace

LiteRtLmBackendAdapter::LiteRtLmBackendAdapter()
    : pool_(LiteRtLmBackendAdapter::loadEngine) {}

std::shared_ptr<LiteRtLmEngine> LiteRtLmBackendAdapter::loadEngine(
    const std::string& modelPath,
    const edgekernel::ai::runtime::RuntimeRequest& request) {
  auto parsed = deserializeEngineConfig(request.backend_config_json);
  if (!parsed) return nullptr;
  EngineConfig config = std::move(*parsed);
  if (config.modelPath.empty()) config.modelPath = modelPath;

  auto model_caps = detectModelCapabilities(modelPath);
  auto resolved = resolveBackends(config, model_caps);
  auto& health = ::edgekernel::ai::runtime::RuntimeHost::instance().gpuHealth();

  std::unique_ptr<::litert::lm::Engine> vendor_engine;
  const auto outcome = createWithFallback(
      config, model_caps, resolved, health,
      [&](Backend text, std::optional<Backend> vision,
          std::optional<Backend> audio) {
        auto res = createVendorEngine(modelPath, text, vision, audio);
        if (!res.ok()) return res.status();
        vendor_engine = std::move(*res);
        return absl::OkStatus();
      });

  if (!outcome || !vendor_engine) return nullptr;

  return std::make_shared<LiteRtLmEngine>(
      config, std::move(vendor_engine), model_caps, outcome->vision_available,
      outcome->audio_available, outcome->tier);
}

std::shared_ptr<edgekernel::ai::runtime::IBackendSession>
LiteRtLmBackendAdapter::createSession(
    const std::string& modelPath,
    const edgekernel::ai::runtime::RuntimeRequest& request) {
  auto engine = pool_.acquireEngine(modelPath, request);
  if (!engine) return nullptr;
  return std::make_shared<LiteRtLmChatSession>(std::move(engine));
}

size_t LiteRtLmBackendAdapter::loadedModelCount() const {
  return pool_.loadedEngineCount();
}

}  // namespace edgekernel::litertlm

#else  // !EDGEKERNEL_WITH_LITERTLM

namespace edgekernel::litertlm {

LiteRtLmBackendAdapter::LiteRtLmBackendAdapter()
    : pool_([](const std::string&,
               const edgekernel::ai::runtime::RuntimeRequest&) {
        return nullptr;
      }) {}

std::shared_ptr<LiteRtLmEngine> LiteRtLmBackendAdapter::loadEngine(
    const std::string&, const edgekernel::ai::runtime::RuntimeRequest&) {
  return nullptr;
}

std::shared_ptr<edgekernel::ai::runtime::IBackendSession>
LiteRtLmBackendAdapter::createSession(
    const std::string&, const edgekernel::ai::runtime::RuntimeRequest&) {
  return nullptr;
}

size_t LiteRtLmBackendAdapter::loadedModelCount() const { return 0; }

}  // namespace edgekernel::litertlm

#endif  // EDGEKERNEL_WITH_LITERTLM
