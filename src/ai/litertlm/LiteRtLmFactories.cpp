#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLm.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLmChatCompletion.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLmEmbedding.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLmTextGeneration.h>

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEmbedding.h"
#include "LiteRtLmTextGeneration.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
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
  ::cortexkernel::litertlm::LiteRtLmChatCompletion::Config config{
      model_id, toEngineConfig(settings)};
  return std::make_shared<::cortexkernel::litertlm::LiteRtLmChatCompletion>(
      config);
}

std::shared_ptr<::cortexkernel::litertlm::LiteRtLmTextGeneration>
LiteRtLmTextGeneration::make_internal(const std::string& model_id,
                                      const ai::AiSettings& settings) {
  ::cortexkernel::litertlm::LiteRtLmTextGeneration::Config config{
      model_id, toEngineConfig(settings)};
  return std::make_shared<::cortexkernel::litertlm::LiteRtLmTextGeneration>(
      config);
}

std::shared_ptr<::cortexkernel::litertlm::LiteRtLmEmbedding>
LiteRtLmEmbedding::make_internal(const std::string& model_id,
                                 const ai::AiSettings& settings) {
  ::cortexkernel::litertlm::LiteRtLmEmbedding::Config config{
      model_id,
      ::cortexkernel::litertlm::EmbeddingSessionConfig{settings.model_path, 0,
                                                       settings.accelerator,
                                                       settings.allow_fallback},
      settings.normalize_embeddings};
  return std::make_shared<::cortexkernel::litertlm::LiteRtLmEmbedding>(config);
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
