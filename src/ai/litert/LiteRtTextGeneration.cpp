#include "LiteRtTextGeneration.h"

#include <com/cortexswarm/cortexkernel/core/StreamingListener.h>

#include <iostream>

#ifdef CORTEX_WITH_LITERT_LM
#include "runtime/conversation/conversation.h"
#endif

namespace cortexkernel::litert {

LiteRtTextGeneration::LiteRtTextGeneration(const Config& config) : config_(config) {
#ifdef CORTEX_WITH_LITERT_LM
  engine_ = std::make_shared<LiteRtEngine>(config.engineConfig);
#endif
}

std::string LiteRtTextGeneration::fetch_model_id() { return config_.modelId; }

std::unordered_map<std::string, std::string> LiteRtTextGeneration::fetch_attributes() {
  return {{"streaming_capability", "TOKEN"},
          {"supports_vision", "false"},
          {"supports_audio", "false"}};
}

com::cortexswarm::cortexkernel::core::InferenceResult LiteRtTextGeneration::run_generation(
    const std::string& prompt, const com::cortexswarm::cortexkernel::core::ExecutionSettings&) {
#ifndef CORTEX_WITH_LITERT_LM
  (void)prompt;
  return errorResult("LiteRT-LM not compiled in");
#else
  auto config = litert::lm::ConversationConfig::CreateDefault(engine_->engine());
  if (!config.ok()) {
    return errorResult(std::string(config.status().message()));
  }
  auto conv = litert::lm::Conversation::Create(engine_->engine(), **config);
  if (!conv.ok()) {
    return errorResult(std::string(conv.status().message()));
  }
  auto response =
      (*conv)->SendMessage(litert::lm::JsonMessage{{"role", "user"}, {"content", prompt}});
  if (!response.ok()) {
    return errorResult(std::string(response.status().message()));
  }
  com::cortexswarm::cortexkernel::core::InferenceResult result;
  result.finish_reason = com::cortexswarm::cortexkernel::core::FinishReason::STOP;
  result.text = (*std::get_if<litert::lm::JsonMessage>(&(*response)))["content"]
                    .template get<std::string>();
  return result;
#endif
}

void LiteRtTextGeneration::run_generation_streaming(
    const std::string& prompt, const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings,
    const std::shared_ptr<com::cortexswarm::cortexkernel::core::StreamingListener>& listener) {
  auto result = run_generation(prompt, settings);
  if (result.metadata.find("error") != result.metadata.end()) {
    listener->on_error(result.metadata["error"]);
    return;
  }
  com::cortexswarm::cortexkernel::core::StreamChunk chunk;
  chunk.index = 0;
  chunk.text = result.text;
  listener->on_chunk(chunk);
  listener->on_complete(std::nullopt);
}

com::cortexswarm::cortexkernel::core::ModelInfo LiteRtTextGeneration::fetch_model_info() {
  com::cortexswarm::cortexkernel::core::ModelInfo info;
  info.model_id = config_.modelId;
  info.attributes = fetch_attributes();
  return info;
}

com::cortexswarm::cortexkernel::core::InferenceResult LiteRtTextGeneration::errorResult(
    const std::string& message) {
  std::cerr << "[LiteRt] " << message << "\n";  // TODO: replace with project logger
  com::cortexswarm::cortexkernel::core::InferenceResult result;
  result.finish_reason = com::cortexswarm::cortexkernel::core::FinishReason::OTHER;
  result.metadata["error"] = message;
  return result;
}

}  // namespace cortexkernel::litert
