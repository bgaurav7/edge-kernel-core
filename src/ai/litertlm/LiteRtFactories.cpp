#include "LiteRtChatCompletion.h"
#include "LiteRtEmbedding.h"
#include "LiteRtTextGeneration.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtChatCompletion.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtEmbedding.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtSettings.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtTextGeneration.h>

namespace com::cortexswarm::cortexkernel::ai::litertlm {

std::shared_ptr<LiteRtChatCompletion> LiteRtChatCompletion::make(
    const std::string& model_id, const LiteRtSettings& settings) {
  ::cortexkernel::litertlm::LiteRtChatCompletion::Config config{
      model_id,
      ::cortexkernel::litertlm::EngineConfig{
          settings.model_path, settings.accelerator, settings.allow_fallback,
          settings.enable_vision, settings.enable_audio,
          settings.vision_accelerator, settings.audio_accelerator,
          static_cast<int>(settings.wait_timeout_seconds)}};
  return std::make_shared<::cortexkernel::litertlm::LiteRtChatCompletion>(config);
}

std::shared_ptr<LiteRtTextGeneration> LiteRtTextGeneration::make(
    const std::string& model_id, const LiteRtSettings& settings) {
  ::cortexkernel::litertlm::LiteRtTextGeneration::Config config{
      model_id,
      ::cortexkernel::litertlm::EngineConfig{
          settings.model_path, settings.accelerator, settings.allow_fallback,
          settings.enable_vision, settings.enable_audio,
          settings.vision_accelerator, settings.audio_accelerator,
          static_cast<int>(settings.wait_timeout_seconds)}};
  return std::make_shared<::cortexkernel::litertlm::LiteRtTextGeneration>(config);
}

std::shared_ptr<LiteRtEmbedding> LiteRtEmbedding::make(
    const std::string& model_id, const LiteRtSettings& settings) {
  ::cortexkernel::litertlm::LiteRtEmbedding::Config config{
      model_id,
      ::cortexkernel::litertlm::EmbeddingSessionConfig{
          settings.model_path,
          0,
          settings.accelerator,
          settings.allow_fallback},
      settings.normalize_embeddings};
  return std::make_shared<::cortexkernel::litertlm::LiteRtEmbedding>(config);
}

}  // namespace com::cortexswarm::cortexkernel::ai::litertlm
