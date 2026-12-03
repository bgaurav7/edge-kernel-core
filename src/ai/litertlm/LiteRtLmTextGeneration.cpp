#include "LiteRtLmTextGeneration.h"

#include <edgekernel/core/ai/MetadataKeys.h>
#include <edgekernel/core/ai/MetadataValues.h>
#include <edgekernel/core/runtime/InferenceSession.h>

#include <iostream>

#include "LiteRtLmChatMapping.h"
#include "LiteRtLmWire.h"
#include "ai/runtime/cancellation/CancellationScope.h"
#include "ai/runtime/connector/ConnectorRuntimeSession.h"
#include "ai/runtime/connector/InferenceSubmission.h"
#include "ai/runtime/connector/SyncInferenceJob.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/interfaces/BackendInterfaces.h"
#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"
#include "ai/runtime/sessions/SessionCoordinator.h"

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;
namespace runtime = ::edgekernel::ai::runtime;
using ai::MetadataKeys;
using ai::MetadataValues;

LiteRtLmTextGeneration::LiteRtLmTextGeneration(
    const Config& config,
    const std::shared_ptr<::edgekernel::core::runtime::InferenceSession>&
        session)
    : config_(config),
      session_ctx_(std::make_unique<runtime::ConnectorRuntimeSession>(
          session->get_id(), false /* owns_session */)) {}

LiteRtLmTextGeneration::~LiteRtLmTextGeneration() { cancel(); }

std::string LiteRtLmTextGeneration::fetch_model_id() { return config_.modelId; }

std::unordered_map<std::string, std::string>
LiteRtLmTextGeneration::fetch_attributes() {
  return {{MetadataKeys::STREAMING_CAPABILITY,
           MetadataValues::STREAMING_CAPABILITY_TOKEN},
          {MetadataKeys::SUPPORTS_VISION, MetadataValues::VALUE_FALSE},
          {MetadataKeys::SUPPORTS_AUDIO, MetadataValues::VALUE_FALSE}};
}

ai::InferenceResult LiteRtLmTextGeneration::run_generation(
    const std::string& prompt, const ai::ExecutionSettings& settings) {
#ifndef EDGEKERNEL_WITH_LITERTLM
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

  auto job = std::make_shared<runtime::SyncInferenceJob>();
  job->session = backend;
  job->request = std::move(req);

  auto logical_session_for_qos = session_ctx_->logical();
  job->setQoS(logical_session_for_qos
                  ? logical_session_for_qos->executionPriority()
                  : runtime::SchedulerPriorityTier::NORMAL);

  job->setCancellation(
      runtime::CancellationScope::create("inference", logical->cancellation()));

  if (!runtime::RuntimeHost::instance().scheduler().executeSync(job)) {
    return errorResult("Request rejected: thermal or memory pressure too high");
  }
  if (job->state() == runtime::RequestState::FAILED) {
    return std::move(job->response.result);
  }
  if (job->state() == runtime::RequestState::CANCELLED) {
    auto result = errorResult("inference cancelled");
    result.finish_reason = ai::FinishReason::CANCELLED;
    return result;
  }
  return std::move(job->response.result);
#endif
}

void LiteRtLmTextGeneration::run_generation_streaming(
    const std::string& prompt, const ai::ExecutionSettings& settings,
    const std::shared_ptr<ai::StreamingCallback>& listener) {
  if (!listener) return;
#ifndef EDGEKERNEL_WITH_LITERTLM
  (void)prompt;
  (void)settings;
  listener->on_error("LiteRT-LM not compiled in");
#else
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
  req.listener = listener;

  auto job = backend->executeStreaming(req);
  if (!job) return;
  runtime::InferenceSubmission::submitStreaming(std::move(job),
                                                session_ctx_->id(), listener);

#endif
}

ai::ModelInfo LiteRtLmTextGeneration::fetch_model_info() {
  ai::ModelInfo info;
  info.model_id = config_.modelId;
  info.display_name = "LiteRT-LM Text Generation Model";
  info.attributes = fetch_attributes();
  return info;
}

void LiteRtLmTextGeneration::cancel() {
  if (auto logical = session_ctx_->logical()) {
    if (auto backend = logical->getBackendSession()) {
      backend->cancel();
    }
  }
}

ai::InferenceResult LiteRtLmTextGeneration::errorResult(
    const std::string& message) {
  ai::InferenceResult res;
  res.finish_reason = ai::FinishReason::OTHER;
  res.metadata[MetadataKeys::ERROR] = message;
  return res;
}

}  // namespace edgekernel::litertlm
