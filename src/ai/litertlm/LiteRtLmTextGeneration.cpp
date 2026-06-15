#include "LiteRtLmTextGeneration.h"

#include <cortexkernel/core/ai/JsonKeys.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/MetadataValues.h>
#include <cortexkernel/core/ai/StreamingCallback.h>
#include <cortexkernel/core/ai/StreamingChunk.h>

#include <iostream>

#include "LiteRtLmChatMapping.h"
#include "LiteRtLmWire.h"
#include "ai/runtime/governance/GpuHealthState.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/orchestration/ModelOrchestrator.h"
#include "ai/runtime/sessions/SessionCoordinator.h"
#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"
#include "ai/runtime/interfaces/BackendInterfaces.h"
#include "ai/runtime/connector/ConnectorRuntimeSession.h"
#include "ai/runtime/connector/InferenceSubmission.h"
#include "absl/log/log.h"

namespace runtime = ::cortexkernel::ai::runtime;

#ifdef CK_WITH_LITERTLM
#include <thread>

#include "LiteRtLmChatSession.h"
#include "LiteRtLmStreamingContext.h"
#include "absl/time/time.h"
#include "runtime/engine/engine.h"
#include "runtime/proto/sampler_params.pb.h"
#include "LiteRtLmBackendAdapter.h"
#endif

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
namespace {
using MetadataKeys = ai::MetadataKeys;
using MetadataValues = ai::MetadataValues;

#ifdef CK_WITH_LITERTLM
#endif
}  // namespace

LiteRtLmTextGeneration::LiteRtLmTextGeneration(const Config& config, const runtime::RuntimeRequest& request)
    : config_(config),
      session_ctx_(std::make_unique<runtime::ConnectorRuntimeSession>(
          config.modelId, config.agent_scope)) {
#ifdef CK_WITH_LITERTLM
  auto session_res = runtime::RuntimeHost::instance().orchestrator().createSession(
      config_.engineConfig.modelPath, request);
      
  if (session_res.ok()) {
    if (auto logical = session_ctx_->logical()) {
      logical->attachBackendSession(session_res.value());
    }
  } else {
    LOG(ERROR) << "Failed to acquire backend session for " << config_.engineConfig.modelPath 
               << ": " << session_res.status().message();
  }
#endif
}

LiteRtLmTextGeneration::LiteRtLmTextGeneration(const Config& config)
    : config_(config),
      session_ctx_(std::make_unique<runtime::ConnectorRuntimeSession>(
          config.modelId, config.agent_scope)) {
#ifdef CK_WITH_LITERTLM
  auto session_res = runtime::RuntimeHost::instance().orchestrator().createSession(
      config_.engineConfig.modelPath, runtime::RuntimeRequest{});
      
  if (session_res.ok()) {
    if (auto logical = session_ctx_->logical()) {
      logical->attachBackendSession(session_res.value());
    }
  } else {
    LOG(ERROR) << "Failed to acquire backend session for " << config_.engineConfig.modelPath 
               << ": " << session_res.status().message();
  }
#endif
}

#ifdef CK_WITH_LITERTLM
LiteRtLmTextGeneration::LiteRtLmTextGeneration(
    const Config& config, std::shared_ptr<LiteRtLmEngine> engine)
    : config_(config),
      session_ctx_(std::make_unique<runtime::ConnectorRuntimeSession>(
          config.modelId, config.agent_scope)) {
  // Test/Legacy constructor: wrap engine and attach.
  auto session = std::make_shared<LiteRtLmChatSession>(std::move(engine));
  if (auto logical = session_ctx_->logical()) {
    logical->attachBackendSession(
        std::static_pointer_cast<runtime::IBackendSession>(session));
  }
}
#endif

LiteRtLmTextGeneration::~LiteRtLmTextGeneration() { cancel(); }

std::string LiteRtLmTextGeneration::fetch_model_id() { return config_.modelId; }

std::unordered_map<std::string, std::string>
LiteRtLmTextGeneration::fetch_attributes() {
  return {{MetadataKeys::STREAMING_CAPABILITY, MetadataValues::STREAMING_CAPABILITY_TOKEN},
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
  auto logical = session_ctx_->logical();
  if (!logical) return errorResult("Logical session not found");
  
  auto backend = logical->getBackendSession();
  if (!backend) return errorResult("Backend session not attached");

  runtime::RuntimeRequest req;
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = prompt;
  msg.parts = {part};
  req.history = {msg};
  req.settings = settings;
  req.sessionId = logical->id();

  auto res = backend->execute(req);
  return std::move(res.result);
#endif
}

void LiteRtLmTextGeneration::run_generation_streaming(
    const std::string& prompt, const ai::ExecutionSettings& settings,
    const std::shared_ptr<ai::StreamingCallback>& listener) {
  if (!listener) return;
#ifndef CK_WITH_LITERTLM
  (void)prompt;
  (void)settings;
  listener->on_error("LiteRT-LM not compiled in");
#else
  auto self = shared_from_this();
  auto context = std::make_shared<LiteRtLmStreamingContext>(listener);
  {
    std::lock_guard<std::mutex> lock(active_context_mutex_);
    active_context_ = context;
  }

  auto logical = session_ctx_->logical();
  if (!logical) {
    listener->on_error("Logical session not found");
    return;
  }

  auto backend = logical->getBackendSession();
  if (!backend) {
    listener->on_error("Backend session not attached");
    return;
  }

  class TextInferenceJob : public runtime::IInferenceJob {
   public:
    TextInferenceJob(std::shared_ptr<LiteRtLmTextGeneration> self,
                    std::shared_ptr<LiteRtLmStreamingContext> ctx,
                    std::shared_ptr<runtime::IBackendSession> backend,
                    std::shared_ptr<ai::StreamingCallback> listener,
                    std::string prompt, ai::ExecutionSettings settings)
        : self(std::move(self)),
          ctx(std::move(ctx)),
          backend(std::move(backend)),
          listener_(std::move(listener)),
          prompt(std::move(prompt)),
          settings(std::move(settings)) {}

    void execute() override {
      setState(runtime::RequestState::PREFILL);

      runtime::RuntimeRequest req;
      ai::ChatMessage msg;
      msg.role = ai::ChatRole::USER;
      ai::ContentPart part;
      part.type = ai::ContentPartType::TEXT;
      part.text = prompt;
      msg.parts = {part};
      req.history = {msg};
      req.settings = settings;
      req.listener = listener_;

      auto job = backend->executeStreaming(req);
      if (!job) {
          ctx->on_wait_complete(absl::InternalError("Failed to create backend job"));
          return;
      }
      job->setCancellation(cancellation());
      job->execute();
    }

    void cancel() override { self->cancel(); }

   private:
    std::shared_ptr<LiteRtLmTextGeneration> self;
    std::shared_ptr<LiteRtLmStreamingContext> ctx;
    std::shared_ptr<runtime::IBackendSession> backend;
    std::shared_ptr<ai::StreamingCallback> listener_;
    std::string prompt;
    ai::ExecutionSettings settings;
  };

  auto job = std::make_shared<TextInferenceJob>(
      self, context, backend, listener, prompt, settings);
  runtime::InferenceSubmission::submitStreaming(std::move(job), logical->id(), listener);
#endif
}

ai::ModelInfo LiteRtLmTextGeneration::fetch_model_info() {
  ai::ModelInfo info;
  info.model_id = config_.modelId;
  info.display_name = "LiteRT-LM Model (Text)";
  info.attributes = fetch_attributes();
  return info;
}

void LiteRtLmTextGeneration::cancel() {
#ifdef CK_WITH_LITERTLM
  std::shared_ptr<LiteRtLmStreamingContext> ctx;
  {
    std::lock_guard<std::mutex> lock(active_context_mutex_);
    ctx = active_context_.lock();
  }
  if (ctx) ctx->cancel();

  auto logical = session_ctx_->logical();
  if (logical) {
      auto backend = logical->getBackendSession();
      if (backend) backend->cancel();
  }
#endif
}

ai::InferenceResult LiteRtLmTextGeneration::errorResult(const std::string& message) {
  ai::InferenceResult result;
  result.finish_reason = ai::FinishReason::OTHER;
  result.metadata[MetadataKeys::ERROR] = message;
  return result;
}

}  // namespace cortexkernel::litertlm
