#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLm.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLmChatCompletion.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLmEmbedding.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLmTextGeneration.h>

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEmbedding.h"
#include "LiteRtLmTextGeneration.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"
#include "LiteRtLmEngineConfigJson.h"

#include <nlohmann/json.hpp>
#include "absl/log/log.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

// Suppress deprecated-constructor warnings for the make_internal functions.
// These ARE the canonical factory path — the [[deprecated]] annotation exists
// to warn callers that bypass the factory, not the factory itself.
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
namespace runtime = ::cortexkernel::ai::runtime;

namespace {

// Metal prebuilt packaging on iOS has the wrong architecture, so probe always
// fails. Disable it by default on iOS; users can re-enable if needed.
bool resolveProbeMultimodal(bool requested) {
#if defined(__APPLE__) && defined(TARGET_OS_IOS) && TARGET_OS_IOS
  (void)requested;
  return false;
#else
  return requested;
#endif
}

::cortexkernel::litertlm::EngineConfig toEngineConfig(
    const ai::AiSettings& settings) {
  return ::cortexkernel::litertlm::EngineConfig{
      settings.model_path,
      settings.accelerator,
      settings.allow_fallback,
      settings.enable_vision,
      settings.enable_audio,
      settings.vision_accelerator,
      settings.audio_accelerator,
      static_cast<int>(settings.wait_timeout_seconds),
      settings.allow_modality_fallback,
      resolveProbeMultimodal(settings.probe_multimodal_on_init),
      {},  // probeImageBase64: use built-in default
      settings.history_overflow_policy,
      static_cast<int>(settings.max_history_tokens),
      settings.enable_speculative_decoding,
      settings.model_family};
}

}  // namespace

std::shared_ptr<::cortexkernel::litertlm::LiteRtLmChatCompletion>
LiteRtLmChatCompletion::make_internal(const std::string& model_id,
                                      const ai::AiSettings& settings) {
  auto engine_cfg = toEngineConfig(settings);
  ::cortexkernel::litertlm::LiteRtLmChatCompletion::Config config{
      model_id, engine_cfg, nullptr};

  runtime::RuntimeRequest req;
  req.backend_config_json = serializeEngineConfig(engine_cfg);

  auto conn = std::make_shared<::cortexkernel::litertlm::LiteRtLmChatCompletion>(config, req);
  if (!conn->has_backend()) {
    LOG(ERROR) << "[LiteRtLmChatCompletion] No backend session attached for '"
               << engine_cfg.modelPath << "'. "
               << "Ensure Kernel::make() is called before creating connectors "
               << "and that a capable backend is registered. "
               << "Factory returning nullptr — caller must check before use.";
    return nullptr;
  }
  return conn;
}

std::shared_ptr<::cortexkernel::litertlm::LiteRtLmTextGeneration>
LiteRtLmTextGeneration::make_internal(const std::string& model_id,
                                      const ai::AiSettings& settings) {
  auto engine_cfg = toEngineConfig(settings);
  ::cortexkernel::litertlm::LiteRtLmTextGeneration::Config config{
      model_id, engine_cfg, nullptr};

  runtime::RuntimeRequest req;
  req.backend_config_json = serializeEngineConfig(engine_cfg);

  auto conn = std::make_shared<::cortexkernel::litertlm::LiteRtLmTextGeneration>(config, req);
  if (!conn->has_backend()) {
    LOG(ERROR) << "[LiteRtLmTextGeneration] No backend session attached for '"
               << engine_cfg.modelPath << "'. "
               << "Ensure Kernel::make() is called before creating connectors "
               << "and that a capable backend is registered. "
               << "Factory returning nullptr — caller must check before use.";
    return nullptr;
  }
  return conn;
}

std::shared_ptr<::cortexkernel::litertlm::LiteRtLmEmbedding>
LiteRtLmEmbedding::make_internal(const std::string& model_id,
                                 const ai::AiSettings& settings) {
  EmbeddingSessionConfig esc{settings.model_path, 0,
                             settings.accelerator,
                             settings.allow_fallback};

  ::cortexkernel::litertlm::LiteRtLmEmbedding::Config config{
      model_id, esc, settings.normalize_embeddings, nullptr};

  runtime::RuntimeRequest req;
  req.backend_config_json = serializeEmbeddingConfig(esc);
  req.metadata["task_type"] = "embedding";

  auto conn = std::make_shared<::cortexkernel::litertlm::LiteRtLmEmbedding>(config, req);
  if (!conn->is_backend_available()) {
    LOG(ERROR) << "[LiteRtLmEmbedding] No embedding-capable backend for '"
               << settings.model_path << "'. "
               << "Ensure Kernel::make() is called before creating connectors "
               << "and that a backend with embedding support is registered. "
               << "Factory returning nullptr — caller must check before use.";
    return nullptr;
  }
  return conn;
}

}  // namespace cortexkernel::litertlm

// --- Proxy implementation for Gluecodium-generated LiteRtLm class ---

namespace cortexkernel::core::ai::litertlm {

std::shared_ptr<ChatCompletionConnector> LiteRtLm::make_chat_completion(
    const std::string& model_id, const AiSettings& settings) {
  return ::cortexkernel::litertlm::LiteRtLmChatCompletion::make_internal(
      model_id, settings);
}

std::shared_ptr<TextGenerationConnector> LiteRtLm::make_text_generation(
    const std::string& model_id, const AiSettings& settings) {
  return ::cortexkernel::litertlm::LiteRtLmTextGeneration::make_internal(
      model_id, settings);
}

std::shared_ptr<EmbeddingGenerationConnector> LiteRtLm::make_embedding(
    const std::string& model_id, const AiSettings& settings) {
  return ::cortexkernel::litertlm::LiteRtLmEmbedding::make_internal(model_id,
                                                                    settings);
}

// --- Static make methods for concrete proxy classes ---

std::shared_ptr<LiteRtLmChatCompletion> LiteRtLmChatCompletion::make(
    const std::string& model_id, const AiSettings& settings) {
  return ::cortexkernel::litertlm::LiteRtLmChatCompletion::make_internal(
      model_id, settings);
}

std::shared_ptr<LiteRtLmTextGeneration> LiteRtLmTextGeneration::make(
    const std::string& model_id, const AiSettings& settings) {
  return ::cortexkernel::litertlm::LiteRtLmTextGeneration::make_internal(
      model_id, settings);
}

std::shared_ptr<LiteRtLmEmbedding> LiteRtLmEmbedding::make(
    const std::string& model_id, const AiSettings& settings) {
  return ::cortexkernel::litertlm::LiteRtLmEmbedding::make_internal(model_id,
                                                                    settings);
}

}  // namespace cortexkernel::core::ai::litertlm

#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

