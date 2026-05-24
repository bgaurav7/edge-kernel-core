#include "LiteRtLmTextGeneration.h"

#include <cortexkernel/core/ai/JsonKeys.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/MetadataValues.h>
#include <cortexkernel/core/ai/StreamingCallback.h>
#include <cortexkernel/core/ai/StreamingChunk.h>

#include <iostream>

#include "LiteRtLmChatMapping.h"
#include "LiteRtLmWire.h"
#include "LiteRtLmGpuHealthState.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/sessions/SessionCoordinator.h"
#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"
#include "ai/runtime/interfaces/BackendInterfaces.h"

namespace runtime = ::cortexkernel::ai::runtime;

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
  ::cortexkernel::ai::runtime::RuntimeHost::instance().initialize();
  session_id_ = ::cortexkernel::ai::runtime::RuntimeHost::instance().sessions().createSession(config_.modelId);
#ifdef CK_WITH_LITERTLM
  auto engine = std::make_shared<LiteRtLmEngine>(config.engineConfig);
  // LiteRtLmTextGeneration doesn't use a long-lived ChatSession, 
  // but it still attaches the engine to the logical session for attribute lookup.
  // In Phase 4, the EnginePool will be the owner.
  auto logical_session = ::cortexkernel::ai::runtime::RuntimeHost::instance().sessions().getSession(session_id_);
  if (logical_session) {
      // We don't have a specific TextSession yet, so we just track the engine 
      // via a mock handle or attach nothing. For now, we'll keep the engine 
      // indirectly accessible for fetch_attributes.
  }
#endif
}

#ifdef CK_WITH_LITERTLM
LiteRtLmTextGeneration::LiteRtLmTextGeneration(
    const Config& config, std::shared_ptr<LiteRtLmEngine> engine)
    : config_(config) {
  ::cortexkernel::ai::runtime::RuntimeHost::instance().initialize();
  session_id_ = ::cortexkernel::ai::runtime::RuntimeHost::instance().sessions().createSession(config_.modelId);
}
#endif

LiteRtLmTextGeneration::~LiteRtLmTextGeneration() {
  ::cortexkernel::ai::runtime::RuntimeHost::instance().sessions().destroySession(session_id_);
}

std::string LiteRtLmTextGeneration::fetch_model_id() { return config_.modelId; }

std::unordered_map<std::string, std::string>
LiteRtLmTextGeneration::fetch_attributes() {
  return {
      {MetadataKeys::STREAMING_CAPABILITY,
       MetadataValues::STREAMING_CAPABILITY_TOKEN},
      {MetadataKeys::SUPPORTS_VISION, MetadataValues::VALUE_FALSE},
      {MetadataKeys::SUPPORTS_AUDIO, MetadataValues::VALUE_FALSE},
      {MetadataKeys::MULTIMODAL, MetadataValues::VALUE_FALSE},
      {MetadataKeys::ACCELERATOR,
       acceleratorWireName(config_.engineConfig.accelerator)},
      {MetadataKeys::GPU_INCOMPATIBLE, processGpuHealthState().isGpuPoisoned()
                                           ? MetadataValues::VALUE_TRUE
                                           : MetadataValues::VALUE_FALSE},
      {MetadataKeys::CONNECTOR, "LiteRtLmTextGeneration"}};
}

ai::InferenceResult LiteRtLmTextGeneration::run_generation(
    const std::string& prompt, const ai::ExecutionSettings& settings) {
#ifndef CK_WITH_LITERTLM
  (void)prompt;
  (void)settings;
  return errorResult("LiteRT-LM not compiled in");
#else
  // Synchronous generation for text still creates a temporary engine
  // until EnginePool extraction (Phase 4).
  auto engine = std::make_shared<LiteRtLmEngine>(config_.engineConfig);
  auto lease = engine->acquireLease();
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

  class TextInferenceJob : public runtime::IInferenceJob {
   public:
    TextInferenceJob(std::shared_ptr<LiteRtLmTextGeneration> self,
                     std::shared_ptr<LiteRtLmStreamingContext> ctx,
                     std::shared_ptr<LiteRtLmEngine> engine, std::string prompt,
                     ai::ExecutionSettings settings, Config cfg_copy)
        : self(std::move(self)),
          ctx(std::move(ctx)),
          engine(std::move(engine)),
          prompt(std::move(prompt)),
          settings(std::move(settings)),
          cfg_copy(std::move(cfg_copy)) {}

    void execute() override {
      auto lease = engine->acquireLease();
      if (!lease.ok()) {
        setState(runtime::RequestState::FAILED);
        ctx->on_wait_complete(lease.status());
        return;
      }

      ::litert::lm::SessionConfig session_config =
          ::litert::lm::SessionConfig::CreateDefault();
      applyExecutionSettings(settings, session_config, *lease->engine());

      auto session_result = lease->engine()->CreateSession(session_config);
      if (!session_result.ok()) {
        setState(runtime::RequestState::FAILED);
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
        setState(runtime::RequestState::CANCELLED);
        std::lock_guard<std::mutex> lock(self->active_context_mutex_);
        self->active_session_.reset();
        return;
      }
      setState(runtime::RequestState::STREAMING);

      std::vector<::litert::lm::InputData> contents;
      contents.push_back(::litert::lm::InputText(prompt));

      auto stream_status = session->GenerateContentStream(
          contents,
          [c = ctx](absl::StatusOr<::litert::lm::Responses> chunk) {
            forwardResponsesChunk(c, chunk);
          });

      if (!stream_status.ok()) {
        setState(runtime::RequestState::FAILED);
        std::lock_guard<std::mutex> lock(self->active_context_mutex_);
        self->active_session_.reset();
        ctx->on_wait_complete(stream_status);
        return;
      }
      setState(runtime::RequestState::DECODE);

      auto wait_status = lease->engine()->WaitUntilDone(          absl::Seconds(cfg_copy.engineConfig.waitTimeoutSeconds));
      if (!wait_status.ok()) {
        setState(runtime::RequestState::FAILED);
      }
      {
        std::lock_guard<std::mutex> lock(self->active_context_mutex_);
        self->active_session_.reset();
      }
      ctx->on_wait_complete(wait_status);
    }

    void cancel() override {
      self->cancel();
    }

   private:
    std::shared_ptr<LiteRtLmTextGeneration> self;
    std::shared_ptr<LiteRtLmStreamingContext> ctx;
    std::shared_ptr<LiteRtLmEngine> engine;
    std::string prompt;
    ai::ExecutionSettings settings;
    Config cfg_copy;
  };

  auto job = std::make_shared<TextInferenceJob>(self, ctx, engine, prompt, settings,
                                               cfg_copy);
  if (!runtime::RuntimeHost::instance().scheduler().submit(std::move(job))) {
    listener->on_error("Request rejected by admission control: queue full");
  }
#endif
}

ai::ModelInfo LiteRtLmTextGeneration::fetch_model_info() {
  ai::ModelInfo info;
  info.model_id = config_.modelId;
  info.display_name = "LiteRT-LM Model (Text)";
  info.attributes = fetch_attributes();
#ifdef CK_WITH_LITERTLM
  // Phase 4: Full capability lookup requires an engine handle from the pool.
  info.attributes[MetadataKeys::BACKEND_TIER] = MetadataValues::TIER_REQUESTED;
#else
  info.attributes[MetadataKeys::BACKEND_TIER] = MetadataValues::TIER_STUB;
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

