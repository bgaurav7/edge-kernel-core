#include "LiteRtLmChatCompletion.h"

#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/FinishReason.h>
#include <com/cortexswarm/cortexkernel/core/StreamingListener.h>

#include <iostream>

#ifdef CK_WITH_LITERTLM
#include "LiteRtLmChatSession.h"
#include "LiteRtLmMultimodalMapping.h"
#endif

namespace cortexkernel::litertlm {

LiteRtLmChatCompletion::LiteRtLmChatCompletion(const Config& config) : config_(config) {
#ifdef CK_WITH_LITERTLM
  engine_ = std::make_shared<LiteRtLmEngine>(config.engineConfig);
  session_ = std::make_shared<LiteRtLmChatSession>(engine_);
#endif
}

#ifdef CK_WITH_LITERTLM
LiteRtLmChatCompletion::LiteRtLmChatCompletion(
    const Config& config, std::shared_ptr<LiteRtLmEngine> engine)
    : config_(config), engine_(std::move(engine)) {
  session_ = std::make_shared<LiteRtLmChatSession>(engine_);
}
#endif

std::string LiteRtLmChatCompletion::fetch_model_id() { return config_.modelId; }

std::unordered_map<std::string, std::string> LiteRtLmChatCompletion::fetch_attributes() {
  return {{"streaming_capability", "TOKEN"},
          {"supports_vision", config_.engineConfig.enableVision ? "true" : "false"},
          {"supports_audio", config_.engineConfig.enableAudio ? "true" : "false"}};
}

com::cortexswarm::cortexkernel::core::InferenceResult LiteRtLmChatCompletion::run_completion(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings) {
#ifndef CK_WITH_LITERTLM
  (void)history;
  (void)settings;
  return errorResult("LiteRT-LM not compiled in");
#else
  if (history.empty()) {
    return errorResult("history must not be empty");
  }
  if (history.back().role == com::cortexswarm::cortexkernel::core::ChatRole::SYSTEM) {
    return errorResult("last message must not be SYSTEM role");
  }
  if (auto err = validateMultimodalSupport(history); err.has_value()) {
    return *err;
  }
  return session_->run_completion(history, settings);
#endif
}

void LiteRtLmChatCompletion::run_completion_streaming(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings,
    const std::shared_ptr<com::cortexswarm::cortexkernel::core::StreamingListener>& listener) {
#ifndef CK_WITH_LITERTLM
  (void)history;
  (void)settings;
  listener->on_error("LiteRT-LM not compiled in");
#else
  namespace core = com::cortexswarm::cortexkernel::core;
  if (history.empty()) {
    listener->on_error("history must not be empty");
    return;
  }
  if (history.back().role == core::ChatRole::SYSTEM) {
    listener->on_error("last message must not be SYSTEM role");
    return;
  }
  if (auto err = validateMultimodalSupport(history); err.has_value()) {
    auto it = err->metadata.find("error");
    listener->on_error(it != err->metadata.end() ? it->second : "multimodal validation failed");
    return;
  }
  session_->run_completion_streaming(history, settings, listener);
#endif
}

com::cortexswarm::cortexkernel::core::ModelInfo LiteRtLmChatCompletion::fetch_model_info() {
  com::cortexswarm::cortexkernel::core::ModelInfo info;
  info.model_id = config_.modelId;
  info.attributes = {
      {"streaming_capability", "TOKEN"},
      {"supports_vision", config_.engineConfig.enableVision ? "true" : "false"},
      {"supports_audio", config_.engineConfig.enableAudio ? "true" : "false"},
      {"multimodal",
       (config_.engineConfig.enableVision || config_.engineConfig.enableAudio) ? "true" : "false"},
  };
  return info;
}

com::cortexswarm::cortexkernel::core::InferenceResult LiteRtLmChatCompletion::errorResult(
    const std::string& message) {
  std::cerr << "[LiteRtLm] " << message << "\n";
  com::cortexswarm::cortexkernel::core::InferenceResult result;
  result.finish_reason = com::cortexswarm::cortexkernel::core::FinishReason::OTHER;
  result.metadata["error"] = message;
  return result;
}

#ifdef CK_WITH_LITERTLM
std::optional<com::cortexswarm::cortexkernel::core::InferenceResult>
LiteRtLmChatCompletion::validateMultimodalSupport(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history) const {
  for (const auto& msg : history) {
    if (LiteRtLmMultimodalMapping::containsImage(msg.parts) &&
        !config_.engineConfig.enableVision) {
      return errorResult(
          "Message contains IMAGE content but connector was created with "
          "enableVision=false. Recreate with LiteRtLmSettings(enableVision=true).");
    }
    if (LiteRtLmMultimodalMapping::containsAudio(msg.parts) &&
        !config_.engineConfig.enableAudio) {
      return errorResult(
          "Message contains AUDIO content but connector was created with "
          "enableAudio=false. Recreate with LiteRtLmSettings(enableAudio=true).");
    }
  }
  return std::nullopt;
}
#endif

}  // namespace cortexkernel::litertlm
