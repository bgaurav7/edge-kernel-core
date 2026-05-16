#include "LiteRtLmTextGeneration.h"

#include "LiteRtLmGpuHealthState.h"

#include <com/cortexswarm/cortexkernel/core/StreamingListener.h>

#include <iostream>

#ifdef CK_WITH_LITERTLM
#include "LiteRtLmChatMapping.h"
#include "LiteRtLmStreamingContext.h"

#include "runtime/conversation/conversation.h"
#include "runtime/proto/sampler_params.pb.h"

#include <thread>

namespace {
int resolveTopK(const ::litert::lm::Engine& engine) {
  const auto& meta = engine.GetEngineSettings().GetLlmMetadata();
  if (meta.has_value() && meta->has_sampler_params() &&
      meta->sampler_params().k() > 0) {
    return meta->sampler_params().k();
  }
  return 40;
}
}  // namespace
#endif

namespace cortexkernel::litertlm {

LiteRtLmTextGeneration::LiteRtLmTextGeneration(const Config& config) : config_(config) {
#ifdef CK_WITH_LITERTLM
  engine_ = std::make_shared<LiteRtLmEngine>(config.engineConfig);
#endif
}

std::string LiteRtLmTextGeneration::fetch_model_id() { return config_.modelId; }

std::unordered_map<std::string, std::string> LiteRtLmTextGeneration::fetch_attributes() {
  return {{"streaming_capability", "TOKEN"},
          {"supports_vision", "false"},
          {"supports_audio", "false"}};
}

com::cortexswarm::cortexkernel::core::InferenceResult LiteRtLmTextGeneration::run_generation(
    const std::string& prompt,
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings) {
#ifndef CK_WITH_LITERTLM
  (void)prompt;
  (void)settings;
  return errorResult("LiteRT-LM not compiled in");
#else
  auto leaseResult = engine_->acquireLease();
  if (!leaseResult.ok()) {
    return errorResult(std::string(leaseResult.status().message()));
  }
  auto lease = std::move(*leaseResult);

  auto session_config = ::litert::lm::SessionConfig::CreateDefault();
  if (settings.max_tokens > 0) {
    session_config.SetMaxOutputTokens(settings.max_tokens);
  }
  if (settings.temperature > 0.0f) {
    session_config.GetMutableSamplerParams().set_temperature(settings.temperature);
  }
  if (settings.top_p > 0.0f && settings.top_p <= 1.0f) {
    session_config.GetMutableSamplerParams().set_p(settings.top_p);
    session_config.GetMutableSamplerParams().set_k(resolveTopK(*lease.engine()));
    session_config.GetMutableSamplerParams().set_type(
        ::litert::lm::proto::SamplerParameters::TOP_P);
  }

  auto cfg = ::litert::lm::ConversationConfig::Builder()
                 .SetSessionConfig(session_config)
                 .Build(*lease.engine());
  if (!cfg.ok()) {
    return errorResult(std::string(cfg.status().message()));
  }
  auto conv = ::litert::lm::Conversation::Create(*lease.engine(), *cfg);
  if (!conv.ok()) {
    return errorResult(std::string(conv.status().message()));
  }
  ::litert::lm::Message user_msg;
  user_msg["role"] = "user";
  user_msg["content"] = prompt;
  auto response = (*conv)->SendMessage(user_msg);
  if (!response.ok()) {
    return errorResult(std::string(response.status().message()));
  }
  return MessageToInferenceResult(*response);
#endif
}

void LiteRtLmTextGeneration::run_generation_streaming(
    const std::string& prompt,
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings,
    const std::shared_ptr<com::cortexswarm::cortexkernel::core::StreamingListener>& listener) {
#ifndef CK_WITH_LITERTLM
  (void)prompt;
  (void)settings;
  listener->on_error("LiteRT-LM not compiled in");
#else
  if (prompt.empty()) {
    listener->on_error("prompt must not be empty");
    return;
  }

  auto context = std::make_shared<LiteRtLmStreamingContext>(listener);
  auto engine = engine_;
  auto cfg_copy = config_;

  std::thread([context, engine, prompt, settings, cfg_copy]() mutable {
    auto leaseResult = engine->acquireLease();
    if (!leaseResult.ok()) {
      context->on_wait_complete(leaseResult.status());
      return;
    }
    auto lease = std::move(*leaseResult);

    auto session_config = ::litert::lm::SessionConfig::CreateDefault();
    if (settings.max_tokens > 0)
      session_config.SetMaxOutputTokens(settings.max_tokens);
    if (settings.temperature > 0.0f)
      session_config.GetMutableSamplerParams().set_temperature(settings.temperature);
    if (settings.top_p > 0.0f && settings.top_p <= 1.0f) {
      session_config.GetMutableSamplerParams().set_p(settings.top_p);
      session_config.GetMutableSamplerParams().set_k(resolveTopK(*lease.engine()));
      session_config.GetMutableSamplerParams().set_type(
          ::litert::lm::proto::SamplerParameters::TOP_P);
    }

    auto cfg = ::litert::lm::ConversationConfig::Builder()
                   .SetSessionConfig(session_config)
                   .Build(*lease.engine());
    if (!cfg.ok()) {
      context->on_wait_complete(cfg.status());
      return;
    }
    auto conv_result = ::litert::lm::Conversation::Create(*lease.engine(), *cfg);
    if (!conv_result.ok()) {
      context->on_wait_complete(conv_result.status());
      return;
    }
    // Hold conversation in shared_ptr so the SendMessageAsync callback keeps
    // it alive even if WaitUntilDone times out and this thread exits.
    auto conv = std::shared_ptr<::litert::lm::Conversation>(std::move(*conv_result));

    if (context->is_cancelled()) return;

    ::litert::lm::Message user_msg;
    user_msg["role"] = "user";
    user_msg["content"] = prompt;

    auto status = conv->SendMessageAsync(
        user_msg,
        [context, conv](absl::StatusOr<::litert::lm::Message> chunk) mutable {
          context->on_litert_chunk(std::move(chunk));
        });

    if (!status.ok()) {
      context->on_wait_complete(status);
      return;
    }

    auto wait_status = lease.engine()->WaitUntilDone(
        absl::Seconds(cfg_copy.engineConfig.waitTimeoutSeconds));
    context->on_wait_complete(wait_status);
  }).detach();
#endif
}

com::cortexswarm::cortexkernel::core::ModelInfo LiteRtLmTextGeneration::fetch_model_info() {
  com::cortexswarm::cortexkernel::core::ModelInfo info;
  info.model_id = config_.modelId;
  info.attributes = fetch_attributes();
  return info;
}

com::cortexswarm::cortexkernel::core::InferenceResult LiteRtLmTextGeneration::errorResult(
    const std::string& message) {
  processGpuHealthState().recordInferenceGpuFailure(message);
  std::cerr << "[LiteRtLm] " << message << "\n";
  com::cortexswarm::cortexkernel::core::InferenceResult result;
  result.finish_reason = com::cortexswarm::cortexkernel::core::FinishReason::OTHER;
  result.metadata["error"] = message;
  return result;
}

}  // namespace cortexkernel::litertlm
