#include <litekernel/core/ai/AiSettings.h>
#include <litekernel/core/ai/litertlm/LiteRtLm.h>
#include <litekernel/core/ai/litertlm/LiteRtLmChatCompletion.h>
#include <litekernel/core/ai/litertlm/LiteRtLmEmbedding.h>
#include <litekernel/core/ai/litertlm/LiteRtLmTextGeneration.h>

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEmbedding.h"
#include "LiteRtLmTextGeneration.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace litekernel::litertlm {

namespace ai = ::litekernel::core::ai;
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

::litekernel::litertlm::EngineConfig toEngineConfig(
    const ai::AiSettings& settings) {
  return ::litekernel::litertlm::EngineConfig{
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

std::shared_ptr<::litekernel::litertlm::LiteRtLmChatCompletion>
LiteRtLmChatCompletion::make_internal(const std::string& model_id,
                                      const ai::AiSettings& settings) {
  ::litekernel::litertlm::LiteRtLmChatCompletion::Config config{
      model_id, toEngineConfig(settings)};
  return std::make_shared<::litekernel::litertlm::LiteRtLmChatCompletion>(
      config);
}

std::shared_ptr<::litekernel::litertlm::LiteRtLmTextGeneration>
LiteRtLmTextGeneration::make_internal(const std::string& model_id,
                                      const ai::AiSettings& settings) {
  ::litekernel::litertlm::LiteRtLmTextGeneration::Config config{
      model_id, toEngineConfig(settings)};
  return std::make_shared<::litekernel::litertlm::LiteRtLmTextGeneration>(
      config);
}

std::shared_ptr<::litekernel::litertlm::LiteRtLmEmbedding>
LiteRtLmEmbedding::make_internal(const std::string& model_id,
                                 const ai::AiSettings& settings) {
  ::litekernel::litertlm::LiteRtLmEmbedding::Config config{
      model_id,
      ::litekernel::litertlm::EmbeddingSessionConfig{settings.model_path, 0,
                                                       settings.accelerator,
                                                       settings.allow_fallback},
      settings.normalize_embeddings};
  return std::make_shared<::litekernel::litertlm::LiteRtLmEmbedding>(config);
}

}  // namespace litekernel::litertlm

// --- Proxy implementation for Gluecodium-generated LiteRtLm class ---

namespace litekernel::core::ai::litertlm {

std::shared_ptr<ChatCompletionConnector> LiteRtLm::make_chat_completion(
    const std::string& model_id, const AiSettings& settings) {
  return ::litekernel::litertlm::LiteRtLmChatCompletion::make_internal(
      model_id, settings);
}

std::shared_ptr<TextGenerationConnector> LiteRtLm::make_text_generation(
    const std::string& model_id, const AiSettings& settings) {
  return ::litekernel::litertlm::LiteRtLmTextGeneration::make_internal(
      model_id, settings);
}

std::shared_ptr<EmbeddingGenerationConnector> LiteRtLm::make_embedding(
    const std::string& model_id, const AiSettings& settings) {
  return ::litekernel::litertlm::LiteRtLmEmbedding::make_internal(model_id,
                                                                    settings);
}

// --- Static make methods for concrete proxy classes ---

std::shared_ptr<LiteRtLmChatCompletion> LiteRtLmChatCompletion::make(
    const std::string& model_id, const AiSettings& settings) {
  return ::litekernel::litertlm::LiteRtLmChatCompletion::make_internal(
      model_id, settings);
}

std::shared_ptr<LiteRtLmTextGeneration> LiteRtLmTextGeneration::make(
    const std::string& model_id, const AiSettings& settings) {
  return ::litekernel::litertlm::LiteRtLmTextGeneration::make_internal(
      model_id, settings);
}

std::shared_ptr<LiteRtLmEmbedding> LiteRtLmEmbedding::make(
    const std::string& model_id, const AiSettings& settings) {
  return ::litekernel::litertlm::LiteRtLmEmbedding::make_internal(model_id,
                                                                    settings);
}

}  // namespace litekernel::core::ai::litertlm
