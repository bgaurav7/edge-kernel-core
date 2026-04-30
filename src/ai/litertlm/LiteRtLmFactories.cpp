#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEmbedding.h"
#include "LiteRtLmTextGeneration.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmChatCompletion.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmEmbedding.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmTextGeneration.h>

namespace com::cortexswarm::cortexkernel::ai::litertlm {

std::shared_ptr<LiteRtLmChatCompletion> LiteRtLmChatCompletion::make(
    const std::string& model_id, const LiteRtLmSettings& settings) {
  ::cortexkernel::litertlm::LiteRtLmChatCompletion::Config config{
      model_id,
      ::cortexkernel::litertlm::EngineConfig{
          settings.model_path, settings.accelerator, settings.allow_fallback,
          settings.enable_vision, settings.enable_audio,
          settings.vision_accelerator, settings.audio_accelerator,
          static_cast<int>(settings.wait_timeout_seconds)}};
  return std::make_shared<::cortexkernel::litertlm::LiteRtLmChatCompletion>(config);
}

std::shared_ptr<LiteRtLmTextGeneration> LiteRtLmTextGeneration::make(
    const std::string& model_id, const LiteRtLmSettings& settings) {
  ::cortexkernel::litertlm::LiteRtLmTextGeneration::Config config{
      model_id,
      ::cortexkernel::litertlm::EngineConfig{
          settings.model_path, settings.accelerator, settings.allow_fallback,
          settings.enable_vision, settings.enable_audio,
          settings.vision_accelerator, settings.audio_accelerator,
          static_cast<int>(settings.wait_timeout_seconds)}};
  return std::make_shared<::cortexkernel::litertlm::LiteRtLmTextGeneration>(config);
}

std::shared_ptr<LiteRtLmEmbedding> LiteRtLmEmbedding::make(
    const std::string& model_id, const LiteRtLmSettings& settings) {
  ::cortexkernel::litertlm::LiteRtLmEmbedding::Config config{
      model_id,
      ::cortexkernel::litertlm::EmbeddingSessionConfig{
          settings.model_path,
          0,
          settings.accelerator,
          settings.allow_fallback},
      settings.normalize_embeddings};
  return std::make_shared<::cortexkernel::litertlm::LiteRtLmEmbedding>(config);
}

}  // namespace com::cortexswarm::cortexkernel::ai::litertlm
