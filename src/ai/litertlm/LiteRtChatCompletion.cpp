#include "LiteRtChatCompletion.h"

#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/StreamingListener.h>

#include <iostream>

#ifdef CK_WITH_LITERTLM
#include "LiteRtChatMapping.h"

#include "runtime/conversation/conversation.h"
#endif

namespace cortexkernel::litertlm {

LiteRtChatCompletion::LiteRtChatCompletion(const Config& config) : config_(config) {
#ifdef CK_WITH_LITERTLM
  engine_ = std::make_shared<LiteRtEngine>(config.engineConfig);
#endif
}

std::string LiteRtChatCompletion::fetch_model_id() { return config_.modelId; }

std::unordered_map<std::string, std::string> LiteRtChatCompletion::fetch_attributes() {
  return {{"streaming_capability", "TOKEN"},
          {"supports_vision", config_.engineConfig.enableVision ? "true" : "false"},
          {"supports_audio", config_.engineConfig.enableAudio ? "true" : "false"}};
}

com::cortexswarm::cortexkernel::core::InferenceResult LiteRtChatCompletion::run_completion(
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
  try {
    auto leaseResult = engine_->acquireLease();
    if (!leaseResult.ok()) {
      return errorResult(std::string(leaseResult.status().message()));
    }
    auto lease = std::move(*leaseResult);

    const auto preface = BuildLiteRtPreface(history, settings);
    auto session_config = ::litert::lm::SessionConfig::CreateDefault();
    auto builder = ::litert::lm::ConversationConfig::Builder()
                       .SetSessionConfig(session_config)
                       .SetPreface(preface);
    auto cfg = builder.Build(*lease.engine());
    if (!cfg.ok()) {
      return errorResult(std::string(cfg.status().message()));
    }
    auto conv = ::litert::lm::Conversation::Create(*lease.engine(), *cfg);
    if (!conv.ok()) {
      return errorResult(std::string(conv.status().message()));
    }
    const int last_idx = static_cast<int>(history.size()) - 1;
    for (int i = 0; i < last_idx; ++i) {
      if (history[static_cast<size_t>(i)].role ==
          com::cortexswarm::cortexkernel::core::ChatRole::SYSTEM) {
        continue;
      }
      auto resp = (*conv)->SendMessage(ToLiteRtMessage(history[static_cast<size_t>(i)]));
      if (!resp.ok()) {
        return errorResult(std::string(resp.status().message()));
      }
    }
    auto response = (*conv)->SendMessage(
        ToLiteRtMessage(history[static_cast<size_t>(last_idx)]));
    if (!response.ok()) {
      return errorResult(std::string(response.status().message()));
    }
    return MessageToInferenceResult(*response);
  } catch (const std::exception& e) {
    return errorResult(e.what());
  }
#endif
}

void LiteRtChatCompletion::run_completion_streaming(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings,
    const std::shared_ptr<com::cortexswarm::cortexkernel::core::StreamingListener>& listener) {
  auto result = run_completion(history, settings);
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

com::cortexswarm::cortexkernel::core::ModelInfo LiteRtChatCompletion::fetch_model_info() {
  com::cortexswarm::cortexkernel::core::ModelInfo info;
  info.model_id = config_.modelId;
  info.attributes = fetch_attributes();
  return info;
}

com::cortexswarm::cortexkernel::core::InferenceResult LiteRtChatCompletion::errorResult(
    const std::string& message) {
  std::cerr << "[LiteRt] " << message << "\n";  // TODO: replace with project logger
  com::cortexswarm::cortexkernel::core::InferenceResult result;
  result.finish_reason = com::cortexswarm::cortexkernel::core::FinishReason::OTHER;
  result.metadata["error"] = message;
  return result;
}

}  // namespace cortexkernel::litertlm
