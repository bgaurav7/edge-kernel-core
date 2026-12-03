#include "LiteRtLmChatCompletion.h"

#include <edgekernel/core/ai/ErrorMessages.h>
#include <edgekernel/core/ai/MetadataKeys.h>
#include <edgekernel/core/ai/MetadataValues.h>
#include <edgekernel/core/ai/StreamingCallback.h>
#include <edgekernel/core/ai/ToolCalling.h>

#include <iostream>

#include "LiteRtLmWire.h"
#include "ai/runtime/cancellation/CancellationScope.h"
#include "ai/runtime/connector/InferenceSubmission.h"
#include "ai/runtime/connector/SyncInferenceJob.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"
#include "ai/runtime/policy/ChatRequestPolicy.h"
#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"
#include "ai/runtime/sessions/SessionCoordinator.h"
#include "ai/runtime/telemetry/DiagnosticsProvider.h"
#include "ai/runtime/telemetry/RuntimeTelemetryIds.h"

namespace runtime = ::edgekernel::ai::runtime;

#ifdef EDGEKERNEL_WITH_LITERTLM
#include "LiteRtLmChatSession.h"
#include "LiteRtLmModelFamily.h"
#include "absl/log/log.h"
#include "ai/runtime/governance/GpuHealthState.h"
#endif

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;
namespace runtime = ::edgekernel::ai::runtime;

namespace {
using ai::MetadataKeys;
using ai::MetadataValues;
}  // namespace

LiteRtLmChatCompletion::LiteRtLmChatCompletion(
    const Config& config,
    const std::shared_ptr<::edgekernel::core::runtime::InferenceSession>&
        session)
    : config_(config),
      session_ctx_(std::make_unique<runtime::ConnectorRuntimeSession>(
          session->get_id(), false /* owns_session */)) {}

LiteRtLmChatCompletion::~LiteRtLmChatCompletion() = default;

std::string LiteRtLmChatCompletion::fetch_model_id() { return config_.modelId; }

std::unordered_map<std::string, std::string>
LiteRtLmChatCompletion::fetch_attributes() {
#ifdef EDGEKERNEL_WITH_LITERTLM
  auto logical_session = session_ctx_->logical();
  if (!logical_session) return {};
  auto backend_session = std::dynamic_pointer_cast<LiteRtLmChatSession>(
      logical_session->getBackendSession());
  if (!backend_session) return {};
  auto engine = backend_session->engine();

  const bool vision_cap = engine->modelCapabilities().hasVision;
  const bool audio_cap = engine->modelCapabilities().hasAudio;
  const bool vision_hw = engine->visionAvailable();
  const bool audio_hw = engine->audioAvailable();
  const bool vision =
      config_.engineConfig.enableVision && (vision_cap || vision_hw);
  const bool audio =
      config_.engineConfig.enableAudio && (audio_cap || audio_hw);
  return {{MetadataKeys::STREAMING_CAPABILITY,
           MetadataValues::STREAMING_CAPABILITY_TOKEN},
          {MetadataKeys::SUPPORTS_VISION,
           vision ? MetadataValues::VALUE_TRUE : MetadataValues::VALUE_FALSE},
          {MetadataKeys::SUPPORTS_AUDIO,
           audio ? MetadataValues::VALUE_TRUE : MetadataValues::VALUE_FALSE},
          {MetadataKeys::MULTIMODAL, (vision || audio)
                                         ? MetadataValues::VALUE_TRUE
                                         : MetadataValues::VALUE_FALSE},
          {MetadataKeys::ACCELERATOR,
           acceleratorWireName(config_.engineConfig.accelerator)},
          {MetadataKeys::GPU_INCOMPATIBLE,
           runtime::RuntimeHost::instance().gpuHealth().isGpuPoisoned()
               ? MetadataValues::VALUE_TRUE
               : MetadataValues::VALUE_FALSE},
          {MetadataKeys::CONNECTOR, "LiteRtLmChatCompletion"}};
#else
  return {{MetadataKeys::STREAMING_CAPABILITY,
           MetadataValues::STREAMING_CAPABILITY_TOKEN},
          {MetadataKeys::SUPPORTS_VISION, MetadataValues::VALUE_FALSE},
          {MetadataKeys::SUPPORTS_AUDIO, MetadataValues::VALUE_FALSE},
          {MetadataKeys::MULTIMODAL, MetadataValues::VALUE_FALSE},
          {MetadataKeys::CONNECTOR, "LiteRtLmChatCompletion"}};
#endif
}

ai::InferenceResult LiteRtLmChatCompletion::run_completion(
    const std::vector<ai::ChatMessage>& history,
    const ai::ExecutionSettings& settings) {
#ifndef EDGEKERNEL_WITH_LITERTLM
  (void)history;
  (void)settings;
  return errorResult("LiteRT-LM not compiled in");
#else
  if (auto err = runtime::ChatRequestPolicy::validateRequest(history);
      err.has_value()) {
    return *err;
  }
  auto logical_session = session_ctx_->logical();
  if (!logical_session) return errorResult("Logical session not found");
  auto backend_session = logical_session->getBackendSession();
  if (!backend_session) return errorResult("Backend session not attached");

  runtime::RuntimeRequest runtime_req;
  runtime_req.sessionId = session_ctx_->id();
  runtime_req.history = history;
  runtime_req.settings = settings;

  auto job = std::make_shared<runtime::SyncInferenceJob>();
  job->session = backend_session;
  job->request = std::move(runtime_req);

  // Inherit session priority; fall back to NORMAL if session is unavailable.
  auto logical_session_for_qos = session_ctx_->logical();
  job->setQoS(logical_session_for_qos
                  ? logical_session_for_qos->executionPriority()
                  : runtime::SchedulerPriorityTier::NORMAL);

  job->setCancellation(runtime::CancellationScope::create(
      "inference", logical_session->cancellation()));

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

ai::InferenceResult LiteRtLmChatCompletion::submit_tool_result(
    const ai::ToolResult& result, const ai::ExecutionSettings& settings) {
#ifndef EDGEKERNEL_WITH_LITERTLM
  (void)result;
  (void)settings;
  return errorResult("LiteRT-LM not compiled in");
#else
  const auto history = std::vector<ai::ChatMessage>{
      ai::ToolCalling::tool_result_message(result)};
  if (auto err = runtime::ChatRequestPolicy::validateRequest(history);
      err.has_value()) {
    return *err;
  }
  return run_completion(history, settings);
#endif
}

void LiteRtLmChatCompletion::run_completion_streaming(
    const std::vector<ai::ChatMessage>& history,
    const ai::ExecutionSettings& settings,
    const std::shared_ptr<ai::StreamingCallback>& listener) {
#ifndef EDGEKERNEL_WITH_LITERTLM
  (void)history;
  (void)settings;
  listener->on_error("LiteRT-LM not compiled in");
#else
  if (auto err = runtime::ChatRequestPolicy::validateRequest(history);
      err.has_value()) {
    auto it = err->metadata.find(MetadataKeys::ERROR);
    listener->on_error(it != err->metadata.end() ? it->second
                                                 : "Validation failed");
    return;
  }
  auto logical_session = session_ctx_->logical();
  if (!logical_session) {
    listener->on_error("Logical session not found");
    return;
  }
  auto backend_session = logical_session->getBackendSession();
  if (!backend_session) {
    listener->on_error("Backend session not attached");
    return;
  }

  runtime::RuntimeHost::instance().diagnostics().log_event(
      runtime::telemetry::diagnostic::kSchedulerExecuteStart,
      {{"streaming_chat_completion", "1"}});

  runtime::RuntimeRequest runtime_req;
  runtime_req.sessionId = session_ctx_->id();
  runtime_req.history = history;
  runtime_req.settings = settings;
  runtime_req.listener = listener;

  auto job = backend_session->executeStreaming(runtime_req);
  if (!job) return;
  runtime::InferenceSubmission::submitStreaming(std::move(job),
                                                session_ctx_->id(), listener);
#endif
}

ai::ModelInfo LiteRtLmChatCompletion::fetch_model_info() {
  ai::ModelInfo info;
  info.model_id = config_.modelId;
  info.display_name = "LiteRT-LM Model";
  info.attributes = fetch_attributes();
#ifdef EDGEKERNEL_WITH_LITERTLM
  auto logical_session = session_ctx_->logical();
  if (!logical_session) return info;
  auto backend_session = std::dynamic_pointer_cast<LiteRtLmChatSession>(
      logical_session->getBackendSession());
  if (!backend_session) return info;
  auto engine = backend_session->engine();

  const bool vision = engine->visionAvailable();
  const bool audio = engine->audioAvailable();
  std::string tier;
  switch (engine->creationTier()) {
    case EngineCreationTier::REQUESTED:
      tier = MetadataValues::TIER_REQUESTED;
      break;
    case EngineCreationTier::CPU:
    case EngineCreationTier::CPU_MODALITIES:
      tier = MetadataValues::TIER_CPU_FALLBACK;
      break;
    case EngineCreationTier::TEXT_ONLY:
      tier = MetadataValues::TIER_TEXT_ONLY;
      break;
  }
  const auto caps = engine->modelCapabilities();
  using ai::AiModelFamily;
  auto detectedFamily = config_.engineConfig.modelFamily;
  if (detectedFamily == AiModelFamily::AUTO) {
    detectedFamily = detectModelFamily(config_.engineConfig.modelPath);
  }
  std::string thinkingFmt = MetadataValues::THINKING_NONE;
  switch (detectedFamily) {
    case AiModelFamily::DEEPSEEK_R1:
    case AiModelFamily::QWEN3:
    case AiModelFamily::SMOLLM3:
      thinkingFmt = MetadataValues::THINKING_STANDARD;
      break;
    default:
      break;
  }
  info.attributes[MetadataKeys::VISION_AVAILABLE] =
      vision ? MetadataValues::VALUE_TRUE : MetadataValues::VALUE_FALSE;
  info.attributes[MetadataKeys::AUDIO_AVAILABLE] =
      audio ? MetadataValues::VALUE_TRUE : MetadataValues::VALUE_FALSE;
  info.attributes[MetadataKeys::BACKEND_TIER] = tier;
  info.attributes[MetadataKeys::PROBE_VISION] = MetadataValues::PROBE_NOT_RUN;
  info.attributes[MetadataKeys::PROBE_AUDIO] = MetadataValues::PROBE_NOT_RUN;
  info.attributes[MetadataKeys::MODEL_HAS_VISION] =
      caps.hasVision ? MetadataValues::VALUE_TRUE : MetadataValues::VALUE_FALSE;
  info.attributes[MetadataKeys::MODEL_HAS_AUDIO] =
      caps.hasAudio ? MetadataValues::VALUE_TRUE : MetadataValues::VALUE_FALSE;
  info.attributes[MetadataKeys::MODEL_HAS_MTP_DRAFTER] =
      caps.hasMtpDrafter ? MetadataValues::VALUE_TRUE
                         : MetadataValues::VALUE_FALSE;
  info.attributes[MetadataKeys::SPECULATIVE_DECODING] =
      (caps.hasMtpDrafter && config_.engineConfig.enableSpeculativeDecoding)
          ? MetadataValues::VALUE_TRUE
          : MetadataValues::VALUE_FALSE;
  info.attributes[MetadataKeys::CONTEXT_WINDOW_TOKENS] =
      caps.contextWindowTokens > 0 ? std::to_string(caps.contextWindowTokens)
                                   : MetadataValues::UNKNOWN;
  info.attributes[MetadataKeys::THINKING_TOKEN_FORMAT] = thinkingFmt;
#else
  info.attributes[MetadataKeys::BACKEND_TIER] = MetadataValues::TIER_STUB;
#endif
  return info;
}

void LiteRtLmChatCompletion::cancel() {
#ifdef EDGEKERNEL_WITH_LITERTLM
  auto logical_session = session_ctx_->logical();
  if (logical_session) {
    if (auto backend_session = logical_session->getBackendSession()) {
      backend_session->cancel();
    }
  }
#endif
}

ai::InferenceResult LiteRtLmChatCompletion::errorResult(
    const std::string& message) {
  std::cerr << "[LiteRtLm] " << message << "\n";
  ai::InferenceResult result;
  result.finish_reason = ai::FinishReason::OTHER;
  result.metadata[MetadataKeys::ERROR] = message;
  return result;
}

}  // namespace edgekernel::litertlm
