#include "LiteRtLmTextGeneration.h"

#include <cortexkernel/core/ai/JsonKeys.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/MetadataValues.h>
#include <cortexkernel/core/ai/StreamingCallback.h>
#include <cortexkernel/core/ai/StreamingChunk.h>

#include <iostream>

#include "LiteRtLmGpuHealthState.h"
#include "ai/runtime/host/RuntimeHost.h"

namespace runtime = ::cortexkernel::core::ai::runtime;

#ifdef CK_WITH_LITERTLM
#include <thread>

#include "LiteRtLmStreamingContext.h"
#include "absl/time/time.h"
#include "runtime/engine/engine.h"
#include "runtime/proto/sampler_params.pb.h"
#endif

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
namespace {
using MetadataKeys = ai::MetadataKeys;
using MetadataValues = ai::MetadataValues;

#ifdef CK_WITH_LITERTLM
int resolveTopK(const ::litert::lm::Engine& engine) {
  const auto& meta = engine.GetEngineSettings().GetLlmMetadata();
  if (meta.has_value() && meta->has_sampler_params() &&
      meta->sampler_params().k() > 0) {
    return meta->sampler_params().k();
  }
  return 40;
}

void applyExecutionSettings(
    const ai::ExecutionSettings& settings,
    ::litert::lm::SessionConfig& session_config,
    const ::litert::lm::Engine& engine) {
  if (settings.max_tokens > 0) {
    session_config.SetMaxOutputTokens(settings.max_tokens);
  }
  if (settings.temperature > 0.0f) {
    session_config.GetMutableSamplerParams().set_temperature(
        settings.temperature);
  }
  if (settings.top_p > 0.0f && settings.top_p <= 1.0f) {
    session_config.GetMutableSamplerParams().set_p(settings.top_p);
    session_config.GetMutableSamplerParams().set_k(resolveTopK(engine));
    session_config.GetMutableSamplerParams().set_type(
        ::litert::lm::proto::SamplerParameters::TOP_P);
  }
}

void forwardResponsesChunk(
    const std::shared_ptr<LiteRtLmStreamingContext>& ctx,
    const absl::StatusOr<::litert::lm::Responses>& responses) {
  if (!responses.ok()) {
    ctx->on_litert_chunk(
        absl::StatusOr<::litert::lm::Message>(responses.status()));
    return;
  }
  for (const auto& text : responses->GetTexts()) {
    if (text.empty()) {
      continue;
    }
    ::litert::lm::Message message;
    message[ai::JsonKeys::CONTENT] = text;
    ctx->on_litert_chunk(message);
  }
}
#endif
}  // namespace

LiteRtLmTextGeneration::LiteRtLmTextGeneration(const Config& config)
    : config_(config) {
  runtime::RuntimeHost::instance().initialize();
#ifdef CK_WITH_LITERTLM
  engine_ = std::make_shared<LiteRtLmEngine>(config.engineConfig);
#endif
}

#ifdef CK_WITH_LITERTLM
LiteRtLmTextGeneration::LiteRtLmTextGeneration(
    const Config& config, std::shared_ptr<LiteRtLmEngine> engine)
    : config_(config), engine_(std::move(engine)) {
  runtime::RuntimeHost::instance().initialize();
}
#endif

std::string LiteRtLmTextGeneration::fetch_model_id() { return config_.modelId; }

std::unordered_map<std::string, std::string>
LiteRtLmTextGeneration::fetch_attributes() {
  return {
      {MetadataKeys::STREAMING_CAPABILITY, MetadataValues::STREAMING_CAPABILITY_TOKEN},
      {MetadataKeys::SUPPORTS_VISION, MetadataValues::VALUE_FALSE},
      {MetadataKeys::SUPPORTS_AUDIO, MetadataValues::VALUE_FALSE}};
}

ai::InferenceResult LiteRtLmTextGeneration::run_generation(
    const std::string& prompt, const ai::ExecutionSettings& settings) {
#ifndef CK_WITH_LITERTLM
  (void)prompt;
  (void)settings;
  return errorResult("LiteRT-LM not compiled in");
#else
  auto lease = engine_->acquireLease();
  if (!lease.ok()) {
    return errorResult(std::string(lease.status().message()));
  }

  ::litert::lm::SessionConfig session_config =
      ::litert::lm::SessionConfig::CreateDefault();
  applyExecutionSettings(settings, session_config, *lease->engine());

  auto session = lease->engine()->CreateSession(session_config);
  if (!session.ok()) {
    return errorResult(std::string(session.status().message()));
  }

  std::vector<::litert::lm::InputData> contents;
  contents.push_back(::litert::lm::InputText(prompt));

  auto response = (*session)->GenerateContent(contents);
  if (!response.ok()) {
    return errorResult(std::string(response.status().message()));
  }

  ai::InferenceResult result;
  for (const auto& text : response->GetTexts()) {
    result.text += text;
  }
  result.finish_reason =
      result.text.empty() ? ai::FinishReason::OTHER : ai::FinishReason::STOP;
  return result;
#endif
}

void LiteRtLmTextGeneration::run_generation_streaming(
    const std::string& prompt, const ai::ExecutionSettings& settings,
    const std::shared_ptr<ai::StreamingCallback>& listener) {
#ifndef CK_WITH_LITERTLM
  (void)prompt;
  (void)settings;
  listener->on_error("LiteRT-LM not compiled in");
#else
  if (prompt.empty()) {
    listener->on_error("prompt must not be empty");
    return;
  }

  auto ctx = std::make_shared<LiteRtLmStreamingContext>(listener);
  auto engine = engine_;
  auto cfg_copy = config_;

  {
    std::lock_guard<std::mutex> lock(active_context_mutex_);
    active_context_ = ctx;
  }

  auto self =
      std::static_pointer_cast<LiteRtLmTextGeneration>(shared_from_this());
  ctx->set_pre_terminate_fn([self]() {
    std::lock_guard<std::mutex> lock(self->active_context_mutex_);
    self->active_context_.reset();
    self->active_session_.reset();
  });

  std::thread([self, ctx, engine, prompt, settings, cfg_copy]() mutable {
    auto lease = engine->acquireLease();
    if (!lease.ok()) {
      ctx->on_wait_complete(lease.status());
      return;
    }

    ::litert::lm::SessionConfig session_config =
        ::litert::lm::SessionConfig::CreateDefault();
    applyExecutionSettings(settings, session_config, *lease->engine());

    auto session_result = lease->engine()->CreateSession(session_config);
    if (!session_result.ok()) {
      ctx->on_wait_complete(session_result.status());
      return;
    }

    auto session = std::shared_ptr<::litert::lm::Engine::Session>(
        std::move(*session_result));
    {
      std::lock_guard<std::mutex> lock(self->active_context_mutex_);
      self->active_session_ = session;
    }

    if (ctx->is_cancelled()) {
      std::lock_guard<std::mutex> lock(self->active_context_mutex_);
      self->active_session_.reset();
      return;
    }

    std::vector<::litert::lm::InputData> contents;
    contents.push_back(::litert::lm::InputText(prompt));

    auto stream_status = session->GenerateContentStream(
        contents,
        [ctx](absl::StatusOr<::litert::lm::Responses> chunk) {
          forwardResponsesChunk(ctx, chunk);
        });

    if (!stream_status.ok()) {
      std::lock_guard<std::mutex> lock(self->active_context_mutex_);
      self->active_session_.reset();
      ctx->on_wait_complete(stream_status);
      return;
    }

    auto wait_status = lease->engine()->WaitUntilDone(
        absl::Seconds(cfg_copy.engineConfig.waitTimeoutSeconds));
    {
      std::lock_guard<std::mutex> lock(self->active_context_mutex_);
      self->active_session_.reset();
    }
    ctx->on_wait_complete(wait_status);
  }).detach();
#endif
}

ai::ModelInfo LiteRtLmTextGeneration::fetch_model_info() {
  ai::ModelInfo info;
  info.model_id = config_.modelId;
  info.attributes = fetch_attributes();
#ifdef CK_WITH_LITERTLM
  std::string tier;
  switch (engine_->creationTier()) {
    case EngineCreationTier::REQUESTED:
      tier = MetadataValues::TIER_REQUESTED;
      break;
    case EngineCreationTier::CPU_MODALITIES:
      tier = MetadataValues::TIER_CPU_FALLBACK;
      break;
    case EngineCreationTier::TEXT_ONLY:
      tier = MetadataValues::TIER_TEXT_ONLY;
      break;
  }
  info.attributes[MetadataKeys::BACKEND_TIER] = tier;
#endif
  return info;
}

void LiteRtLmTextGeneration::cancel() {
#ifdef CK_WITH_LITERTLM
  std::shared_ptr<LiteRtLmStreamingContext> ctx;
  std::shared_ptr<::litert::lm::Engine::Session> session;
  {
    std::lock_guard<std::mutex> lock(active_context_mutex_);
    ctx = active_context_.lock();
    session = active_session_;
  }
  if (ctx) {
    ctx->cancel();
  }
  if (session) {
    session->CancelProcess();
  }
#endif
}

ai::InferenceResult LiteRtLmTextGeneration::errorResult(
    const std::string& message) {
  processGpuHealthState().recordInferenceGpuFailure(message);
  std::cerr << "[LiteRtLm] " << message << "\n";
  ai::InferenceResult result;
  result.finish_reason = ai::FinishReason::OTHER;
  result.metadata[MetadataKeys::ERROR] = message;
  return result;
}

}  // namespace cortexkernel::litertlm

