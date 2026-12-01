#include "LiteRtLmChatSession.h"

#include "LiteRtLmModelFamily.h"

#ifdef LITEKERNEL_WITH_LITERTLM

#include <litekernel/core/ai/AiSettings.h>
#include <litekernel/core/ai/ChatMessage.h>
#include <litekernel/core/ai/ContentPart.h>
#include <litekernel/core/ai/ErrorMessages.h>
#include <litekernel/core/ai/JsonKeys.h>
#include <litekernel/core/ai/MetadataKeys.h>
#include <litekernel/core/ai/MetadataValues.h>
#include <litekernel/core/ai/StreamingChunk.h>

#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/sessions/SessionCoordinator.h"
#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"
#include "ai/runtime/interfaces/BackendInterfaces.h"
#include "ai/runtime/telemetry/DiagnosticsProvider.h"
#include "ai/runtime/telemetry/RuntimeTelemetryIds.h"
#include "ai/runtime/kv/HistoryPrefixTracker.h"
#include "ai/runtime/kv/TokenBudgetEstimator.h"
#include "ai/runtime/kv/HistoryTruncator.h"
#include "ai/runtime/governance/RuntimeMemoryReporter.h"
#include "LiteRtLmMultimodalMapping.h"
#include <thread>

namespace runtime = ::litekernel::ai::runtime;

#include "LiteRtLmChatMapping.h"
#include "LiteRtLmConstraintMapping.h"
#include "LiteRtLmWire.h"
#include "ai/runtime/governance/GpuHealthState.h"
#include "ai/runtime/cancellation/CancellationScope.h"
#include "LiteRtLmModelDefaults.h"
#include "LiteRtLmModalityStripping.h"
#include "LiteRtLmResponsePostProcessor.h"
#include "LiteRtLmStreamingContext.h"
#include "LiteRtLmUtils.h"
#include "absl/log/log.h"
#include "absl/time/time.h"

namespace litekernel::litertlm {

namespace {
using ai::MetadataKeys;
using ai::MetadataValues;

runtime::HistoryPrefixTracker& ensureTracker(
    std::unique_ptr<runtime::HistoryPrefixTracker>& tracker) {
  if (!tracker) {
    tracker = std::make_unique<runtime::HistoryPrefixTracker>();
  }
  return *tracker;
}

void syncTrackerFromLiteRtHistory(
    runtime::HistoryPrefixTracker& tracker,
    const std::vector<::litert::lm::Message>& msgs) {
  std::vector<std::string> serialized;
  serialized.reserve(msgs.size());
  for (const auto& msg : msgs) {
    serialized.push_back(msg.dump());
  }
  tracker.syncFromSerializedHistory(serialized);
}

runtime::PrefixDiffResult diffTrackerWithLiteRtConversion(
    const runtime::HistoryPrefixTracker& tracker,
    const std::vector<ai::ChatMessage>& incoming) {
  std::vector<std::string> serialized;
  serialized.reserve(incoming.size());
  for (const auto& msg : incoming) {
    serialized.push_back(ToLiteRtLmMessage(msg).dump());
  }
  return tracker.diffWithSerializedHistory(incoming, serialized);
}

int resolveTopK(const ::litert::lm::Engine& engine) {
  const auto& meta = engine.GetEngineSettings().GetLlmMetadata();
  if (meta.has_value() && meta->has_sampler_params() &&
      meta->sampler_params().k() > 0) {
    return meta->sampler_params().k();
  }
  return 40;
}

}  // namespace

int LiteRtLmChatSession::SettingsSnapshot::toolChoiceMode(
    const std::optional<ai::ToolChoice>& tc) {
  if (!tc.has_value()) return -1;
  return static_cast<int>(tc->mode);
}

std::string LiteRtLmChatSession::SettingsSnapshot::forcedToolName(
    const std::optional<ai::ToolChoice>& tc) {
  if (!tc.has_value() || !tc->forced_tool_name.has_value()) return {};
  return *tc->forced_tool_name;
}

std::size_t LiteRtLmChatSession::SettingsSnapshot::fingerprintTools(
    const std::vector<ai::ToolDefinition>& tools) {
  std::size_t h = 0;
  for (const auto& t : tools) {
    mixHash(h, std::hash<std::string>{}(t.name));
    mixHash(h, std::hash<std::string>{}(t.description));
    for (const auto& p : t.parameters) {
      mixHash(h, std::hash<std::string>{}(p.name));
      mixHash(h, std::hash<std::string>{}(p.description));
      mixHash(h, std::hash<int>{}(static_cast<int>(p.type)));
      mixHash(h, std::hash<bool>{}(p.required));
      for (const auto& ev : p.enum_values) {
        mixHash(h, std::hash<std::string>{}(ev));
      }
    }
  }
  return h;
}

LiteRtLmChatSession::LiteRtLmChatSession(std::shared_ptr<LiteRtLmEngine> engine)
    : engine_(std::move(engine)) {}

void LiteRtLmChatSession::applyConnectorConfig(const EngineConfig& config) {
  connector_config_ = config;
}

EngineConfig LiteRtLmChatSession::effectiveConfig() const {
  EngineConfig cfg = engine_->config();
  if (!connector_config_.has_value()) {
    return cfg;
  }
  const auto& overlay = *connector_config_;
  cfg.historyOverflowPolicy = overlay.historyOverflowPolicy;
  cfg.maxHistoryTokens = overlay.maxHistoryTokens;
  cfg.enableVision = overlay.enableVision;
  cfg.enableAudio = overlay.enableAudio;
  return cfg;
}

bool LiteRtLmChatSession::isStreamingActive() const {
  return streaming_active_.load(std::memory_order_acquire);
}

bool LiteRtLmChatSession::tryBeginStreaming(uint64_t& out_generation) {
  if (streaming_active_.load(std::memory_order_acquire)) {
    return false;
  }
  out_generation = session_gen_.fetch_add(1, std::memory_order_acq_rel) + 1;
  streaming_active_.store(true, std::memory_order_release);
  return true;
}

void LiteRtLmChatSession::endStreamingIfGeneration(uint64_t generation) {
  if (session_gen_.load(std::memory_order_acquire) == generation) {
    streaming_active_.store(false, std::memory_order_release);
    std::lock_guard<std::mutex> active_lock(active_context_mutex_);
    active_context_.reset();
  }
}

void LiteRtLmChatSession::clearStreamingIfGeneration(uint64_t generation) {
  if (session_gen_.load(std::memory_order_acquire) == generation) {
    streaming_active_.store(false, std::memory_order_release);
  }
}

::litert::lm::SessionConfig LiteRtLmChatSession::buildSessionConfig(
    const ai::ExecutionSettings& settings, ai::AiModelFamily family) const {
  auto sc = ::litert::lm::SessionConfig::CreateDefault();
  if (settings.max_tokens > 0) sc.SetMaxOutputTokens(settings.max_tokens);

  const auto defaults = defaultsForFamily(family, settings.enable_thinking);

  if (settings.temperature > 0.0f) {
    sc.GetMutableSamplerParams().set_temperature(settings.temperature);
  } else if (defaults.temperature > 0.0f) {
    sc.GetMutableSamplerParams().set_temperature(defaults.temperature);
  }

  if (settings.top_p > 0.0f && settings.top_p <= 1.0f) {
    sc.GetMutableSamplerParams().set_p(settings.top_p);
    sc.GetMutableSamplerParams().set_k(resolveTopK(engine_->vendorEngine()));
    sc.GetMutableSamplerParams().set_type(
        ::litert::lm::proto::SamplerParameters::TOP_P);
  } else if (defaults.topP > 0.0f) {
    sc.GetMutableSamplerParams().set_p(defaults.topP);
    sc.GetMutableSamplerParams().set_k(resolveTopK(engine_->vendorEngine()));
    sc.GetMutableSamplerParams().set_type(
        ::litert::lm::proto::SamplerParameters::TOP_P);
  }

  const auto& cfg = engine_->config();
  if (cfg.enableVision) sc.SetVisionModalityEnabled(true);
  if (cfg.enableAudio) sc.SetAudioModalityEnabled(true);
  return sc;
}

absl::Status LiteRtLmChatSession::recreateConversation(
    const std::vector<ai::ChatMessage>& preface,
    const ai::ExecutionSettings& settings) {
  conv_.reset();
  tracker_.reset();

  const auto& cfg_engine = engine_->config();
  if (!cached_family_.has_value() ||
      cached_family_ == ai::AiModelFamily::AUTO) {
    ai::AiModelFamily family = cfg_engine.modelFamily;
    if (family == ai::AiModelFamily::AUTO) {
      family =
          ::litekernel::litertlm::detectModelFamily(cfg_engine.modelPath);
    }
    cached_family_ = family;
  }
  const ai::AiModelFamily family = *cached_family_;

  auto sc = buildSessionConfig(settings, family);
  auto preface_obj = BuildLiteRtLmPreface(preface, settings, preface.size());

  const bool supportsThinking =
      ::litekernel::litertlm::familySupportsThinking(family);
  const bool thinkingEnabled = settings.enable_thinking && supportsThinking;

  if (::litekernel::litertlm::familyUsesThinkingTemplateVar(family)) {
    auto* jp = std::get_if<::litert::lm::JsonPreface>(&preface_obj);
    if (jp) {
      jp->extra_context[kExtraEnableThinking] =
          thinkingEnabled ? MetadataValues::VALUE_TRUE
                          : MetadataValues::VALUE_FALSE;
    }
  }

  const bool prefillPreface = !preface.empty();
  auto builder = ::litert::lm::ConversationConfig::Builder()
                     .SetSessionConfig(sc)
                     .SetPreface(preface_obj)
                     .SetPrefillPrefaceOnInit(prefillPreface);
  if (settings.constrained_decoding.has_value()) {
    builder.SetEnableConstrainedDecoding(true).SetConstraintProviderConfig(
        ::litert::lm::LlGuidanceConfig{});
  }
  if (::litekernel::litertlm::familySupportsThinking(family)) {
    std::string startToken, endToken;
    ::litekernel::litertlm::thinkingTokens(family, startToken, endToken);
    if (!startToken.empty()) {
      builder.SetChannels({::litert::lm::Channel{
          .channel_name = ai::JsonKeys::THOUGHT,
          .start = startToken,
          .end = endToken,
      }});
      builder.SetFilterChannelContentFromKvCache(true);
    }
  }

  auto conv_cfg = builder.Build(engine_->vendorEngine());
  if (!conv_cfg.ok()) return conv_cfg.status();

  auto conv = ::litert::lm::Conversation::Create(engine_->vendorEngine(), *conv_cfg);
  if (!conv.ok()) return conv.status();

  conv_ = std::move(*conv);
  tracker_ = std::make_unique<runtime::HistoryPrefixTracker>();
  
  tracked_kv_bytes_ = (settings.max_tokens > 0 ? settings.max_tokens : 1024) * 128;
  runtime::RuntimeMemoryReporter::trackKvCache(tracked_kv_bytes_, true);

  runtime::RuntimeHost::instance().diagnostics().log_event(
      "session.recreated", {{"source", "LiteRtLmChatSession"}});

  last_settings_ = {settings.temperature,
                    settings.top_p,
                    settings.max_tokens,
                    SettingsSnapshot::fingerprintTools(settings.tools),
                    SettingsSnapshot::toolChoiceMode(settings.tool_choice),
                    SettingsSnapshot::forcedToolName(settings.tool_choice),
                    settings.constrained_decoding.has_value(),
                    settings.enable_thinking};
  return absl::OkStatus();
}

ai::ChatMessage LiteRtLmChatSession::responseToAssistantMessage(
    const ::litert::lm::Message& response) const {
  auto inferResult = MessageToInferenceResult(response);
  ai::ContentPart cp;
  cp.type = ai::ContentPartType::TEXT;
  cp.text = inferResult.text;
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::ASSISTANT;
  msg.parts = {std::move(cp)};
  msg.metadata = std::move(inferResult.metadata);
  return msg;
}

ai::InferenceResult LiteRtLmChatSession::errorResult(
    const std::string& message) {
  runtime::RuntimeHost::instance().gpuHealth().recordInferenceGpuFailure(message);
  std::cerr << "[LiteRtLmSession] " << message << "\n";
  ai::InferenceResult result;
  result.finish_reason = ai::FinishReason::OTHER;
  result.metadata[MetadataKeys::ERROR] = message;
  return result;
}

bool LiteRtLmChatSession::responseContainsToolCall(
    const ::litert::lm::Message& response) {
  return response.contains(ai::JsonKeys::TOOL_CALLS) &&
         !response[ai::JsonKeys::TOOL_CALLS].empty();
}

void LiteRtLmChatSession::reset() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (isStreamingActive()) {
    return;
  }
  if (conv_) {
    runtime::RuntimeMemoryReporter::trackKvCache(tracked_kv_bytes_, false);
    tracked_kv_bytes_ = 0;
  }
  conv_.reset();
  pre_tool_snapshot_.reset();
  pending_tool_result_ = false;
  tracker_.reset();
}

absl::StatusOr<::litert::lm::Message> LiteRtLmChatSession::send_blocking(
    const ::litert::lm::Message& message, ::litert::lm::OptionalArgs args) {
  std::shared_ptr<runtime::CancellationScope> scope;
  {
    std::lock_guard<std::mutex> lock(active_context_mutex_);
    scope = sync_scope_.lock();
    sync_conv_ = conv_;
  }
  if (scope && scope->isCancelled()) {
    return absl::CancelledError("inference cancelled");
  }
  return conv_->SendMessage(message, std::move(args));
}

ai::InferenceResult LiteRtLmChatSession::run_cancellable_completion(
    const std::vector<ai::ChatMessage>& history,
    const ai::ExecutionSettings& settings,
    std::shared_ptr<runtime::CancellationScope> scope) {
  if (!scope) scope = runtime::CancellationScope::create("blocking");

  const auto cancelledResult = [] {
    ai::InferenceResult result;
    result.finish_reason = ai::FinishReason::CANCELLED;
    result.metadata[MetadataKeys::ERROR] = "inference cancelled";
    return result;
  };
  if (scope->isCancelled()) return cancelledResult();

  std::unique_lock<std::mutex> turn(blocking_mutex_);
  {
    std::lock_guard<std::mutex> lock(active_context_mutex_);
    sync_scope_ = scope;
  }
  scope->onCancelled([weak = weak_from_this()]() {
    auto self = weak.lock();
    if (!self) return;
    std::shared_ptr<::litert::lm::Conversation> conv;
    {
      std::lock_guard<std::mutex> lock(self->active_context_mutex_);
      conv = self->sync_conv_;
    }
    if (conv) conv->CancelProcess();
  });

  auto result = run_completion(history, settings);

  {
    std::lock_guard<std::mutex> lock(active_context_mutex_);
    sync_scope_.reset();
    sync_conv_.reset();
  }
  if (!scope->isCancelled()) return result;

  // A stopped generation leaves a partial turn: start the next one clean.
  std::lock_guard<std::mutex> lock(mutex_);
  if (!isStreamingActive()) {
    conv_.reset();
    tracker_.reset();
    pre_tool_snapshot_.reset();
    pending_tool_result_ = false;
  }
  return cancelledResult();
}

ai::InferenceResult LiteRtLmChatSession::run_completion(
    const std::vector<ai::ChatMessage>& history,
    const ai::ExecutionSettings& settings) {
  std::lock_guard<std::mutex> lock(mutex_);

  if (isStreamingActive()) {
    return errorResult("streaming in progress; retry after completion");
  }

  if (!engine_) {
    return errorResult("No engine attached to session");
  }

  // Deliver tool output on the live conversation when the model is waiting for
  // a tool result — avoids replaying assistant history through the prefix tracker.
  if (pending_tool_result_ && !history.empty() &&
      history.back().role == ai::ChatRole::TOOL && conv_) {
    pending_tool_result_ = false;
    if (pre_tool_snapshot_) {
      pre_tool_snapshot_.reset();
    }

    const auto tool_wire = ToLiteRtLmMessage(history.back());
    ::litert::lm::OptionalArgs toolArgs;
    toolArgs.decoding_constraint =
        ToLiteRtLmConstraintArg(settings.constrained_decoding);
    auto response = send_blocking(tool_wire, std::move(toolArgs));
    if (!response.ok()) {
      conv_.reset();
      tracker_.reset();
      return errorResult(std::string(response.status().message()));
    }

    conv_->AccessHistory(
        [this](const std::vector<::litert::lm::Message>& msgs) {
          syncTrackerFromLiteRtHistory(ensureTracker(tracker_), msgs);
        });

    if (responseContainsToolCall(*response)) {
      auto clone = conv_->Clone();
      if (clone.ok()) {
        pre_tool_snapshot_ = std::move(*clone);
        pending_tool_result_ = true;
      } else {
        pre_tool_snapshot_.reset();
      }
    } else {
      pre_tool_snapshot_.reset();
    }

    auto result = MessageToInferenceResult(*response);
    if (cached_family_.has_value() &&
        ::litekernel::litertlm::familySupportsThinking(*cached_family_) &&
        result.metadata.find(MetadataKeys::THINKING) == result.metadata.end()) {
      auto processed =
          LiteRtLmResponsePostProcessor::process(result.text, *cached_family_);
      result.text = std::move(processed.answer);
      if (!processed.thinking_content.empty()) {
        result.metadata[MetadataKeys::THINKING] =
            std::move(processed.thinking_content);
      }
    }
    if (!settings.enable_thinking) {
      result.metadata.erase(MetadataKeys::THINKING);
    }
    return result;
  }

  auto diff = diffTrackerWithLiteRtConversion(ensureTracker(tracker_), history);
  bool needRecreate = (diff.kind != runtime::PrefixDiffKind::EXTENSION) || !conv_ ||
                      !last_settings_.matches(settings);

  if (!needRecreate) {
    for (std::size_t i = 0; i + 1 < diff.newMessages.size(); ++i) {
      auto r = send_blocking(ToLiteRtLmMessage(diff.newMessages[i]));
      if (!r.ok()) {
        const std::string err(r.status().message());
        const bool is_template_err =
            err.find("does not start with the previous") != std::string::npos ||
            err.find("template string") != std::string::npos;
        if (is_template_err && pre_tool_snapshot_) {
          conv_ = std::move(pre_tool_snapshot_);
          conv_->AccessHistory(
              [this](const std::vector<::litert::lm::Message>& msgs) {
                syncTrackerFromLiteRtHistory(ensureTracker(tracker_), msgs);
              });
          r = send_blocking(ToLiteRtLmMessage(diff.newMessages[i]));
        }
        if (!r.ok()) {
          needRecreate = true;
          break;
        }
      }
      conv_->AccessHistory(
          [this](const std::vector<::litert::lm::Message>& msgs) {
            syncTrackerFromLiteRtHistory(ensureTracker(tracker_), msgs);
          });
    }
  }

  if (needRecreate) {
    std::vector<ai::ChatMessage> preface;
    if (history.size() > 1) {
      preface.assign(history.begin(), history.end() - 1);
    }
    if (auto s = recreateConversation(preface, settings); !s.ok()) {
      return errorResult(std::string(s.message()));
    }
    pre_tool_snapshot_.reset();
  }

  ::litert::lm::OptionalArgs sendArgs;
  sendArgs.decoding_constraint =
      ToLiteRtLmConstraintArg(settings.constrained_decoding);
  auto response = send_blocking(ToLiteRtLmMessage(history.back()),
                                     std::move(sendArgs));

  if (!response.ok()) {
    const std::string err(response.status().message());
    const bool is_template_err =
        err.find("does not start with the previous") != std::string::npos ||
        err.find("template string") != std::string::npos;
    if (is_template_err && pre_tool_snapshot_) {
      conv_ = std::move(pre_tool_snapshot_);
      conv_->AccessHistory(
          [this](const std::vector<::litert::lm::Message>& msgs) {
            syncTrackerFromLiteRtHistory(ensureTracker(tracker_), msgs);
          });
      ::litert::lm::OptionalArgs retryArgs;
      retryArgs.decoding_constraint =
          ToLiteRtLmConstraintArg(settings.constrained_decoding);
      response = send_blocking(ToLiteRtLmMessage(history.back()),
                                    std::move(retryArgs));
    }
    if (!response.ok()) {
      conv_.reset();
      tracker_.reset();
      pre_tool_snapshot_.reset();
      return errorResult(std::string(response.status().message()));
    }
  }

  conv_->AccessHistory([this](const std::vector<::litert::lm::Message>& msgs) {
    syncTrackerFromLiteRtHistory(ensureTracker(tracker_), msgs);
  });

  if (responseContainsToolCall(*response)) {
    auto clone = conv_->Clone();
    if (clone.ok()) {
      pre_tool_snapshot_ = std::move(*clone);
      pending_tool_result_ = true;
    } else {
      pre_tool_snapshot_.reset();
      pending_tool_result_ = true;
    }
  } else {
    pre_tool_snapshot_.reset();
    pending_tool_result_ = false;
  }

  auto result = MessageToInferenceResult(*response);

  if (cached_family_.has_value() &&
      ::litekernel::litertlm::familySupportsThinking(*cached_family_) &&
      result.metadata.find(MetadataKeys::THINKING) == result.metadata.end()) {
    auto processed =
        LiteRtLmResponsePostProcessor::process(result.text, *cached_family_);
    result.text = std::move(processed.answer);
    if (!processed.thinking_content.empty()) {
      result.metadata[MetadataKeys::THINKING] =
          std::move(processed.thinking_content);
    }
  }

  if (!settings.enable_thinking) {
    result.metadata.erase(MetadataKeys::THINKING);
  }

  return result;
}

class StreamingInferenceJob : public runtime::IInferenceJob {
 public:
  StreamingInferenceJob(std::shared_ptr<LiteRtLmChatSession> session,
                        std::shared_ptr<LiteRtLmStreamingContext> context,
                        std::vector<ai::ChatMessage> history,
                        ai::ExecutionSettings settings)
      : session(std::move(session)),
        context(std::move(context)),
        history(std::move(history)),
        settings(std::move(settings)) {}

  void execute() override {
    uint64_t my_gen = 0;
    bool send_started = false;
    absl::Status setup_status = absl::OkStatus();
    {
      std::lock_guard<std::mutex> lock(session->mutex_);

      if (!session->tryBeginStreaming(my_gen)) {
        setup_status = absl::UnavailableError("streaming already in progress");
      } else {
        {
          std::lock_guard<std::mutex> active_lock(
              session->active_context_mutex_);
          session->active_context_ = context;
          session->running_context_ = context;
        }
        context->set_pre_terminate_fn([s = session, my_gen]() {
          std::lock_guard<std::mutex> lock(s->mutex_);
          s->endStreamingIfGeneration(my_gen);
        });

        if (setup_status.ok()) {
          auto diff = diffTrackerWithLiteRtConversion(
              ensureTracker(session->tracker_), history);
          bool needRecreate = (diff.kind != runtime::PrefixDiffKind::EXTENSION) ||
                              !session->conv_ ||
                              !session->last_settings_.matches(settings) ||
                              diff.newMessages.size() > 1;

          if (needRecreate) {
            std::vector<ai::ChatMessage> preface;
            if (history.size() > 1) {
              preface.assign(history.begin(), history.end() - 1);
            }
            if (auto s = session->recreateConversation(preface, settings);
                !s.ok()) {
              setup_status = s;
            } else {
              session->pre_tool_snapshot_.reset();
            }
          }
        }

        if (setup_status.ok() && (context->is_cancelled() || (cancellation() && cancellation()->isCancelled()))) {
          setup_status = absl::CancelledError("streaming cancelled");
        }

        if (setup_status.ok()) {
          ::litert::lm::OptionalArgs asyncArgs;
          asyncArgs.decoding_constraint =
              ToLiteRtLmConstraintArg(settings.constrained_decoding);
          auto status = session->conv_->SendMessageAsync(
              ToLiteRtLmMessage(history.back()),
              [ctx = context](absl::StatusOr<::litert::lm::Message> chunk) mutable {
                ctx->on_litert_chunk(std::move(chunk));
              },
              std::move(asyncArgs));

          if (!status.ok()) {
            session->conv_.reset();
            session->tracker_.reset();
            setup_status = status;
          } else {
            setState(runtime::RequestState::DECODE);
            send_started = true;
          }
        }
      }
    }

    if (!setup_status.ok()) {
      setState(runtime::RequestState::FAILED);
      context->on_wait_complete(setup_status);
      return;
    }

    if (!send_started || context->is_cancelled() || (cancellation() && cancellation()->isCancelled())) {
      setState(runtime::RequestState::CANCELLED);
      context->on_wait_complete(absl::CancelledError("streaming cancelled"));
      return;
    }
    setState(runtime::RequestState::STREAMING);

    auto wait_status = session->engine_->WaitUntilDone(
        absl::Seconds(session->engine_->config().waitTimeoutSeconds));

    if (!wait_status.ok()) {
        setState(runtime::RequestState::FAILED);
    }

    {
      std::lock_guard<std::mutex> lock(session->mutex_);
      if (session->session_gen_.load(std::memory_order_acquire) == my_gen) {
        if (wait_status.ok() && !context->is_cancelled()) {
          session->conv_->AccessHistory(
              [s = session](const std::vector<::litert::lm::Message>& msgs) {
                syncTrackerFromLiteRtHistory(ensureTracker(s->tracker_), msgs);
              });
        } else {
          session->conv_.reset();
          session->tracker_.reset();
          session->pre_tool_snapshot_.reset();
        }
        session->clearStreamingIfGeneration(my_gen);
      }
    }

    context->on_wait_complete(wait_status);
  }

  void cancel() override {
    session->cancel_stream(context);
  }

 private:
  std::shared_ptr<LiteRtLmChatSession> session;
  std::shared_ptr<LiteRtLmStreamingContext> context;
  std::vector<ai::ChatMessage> history;
  ai::ExecutionSettings settings;
};

std::shared_ptr<runtime::IInferenceJob> LiteRtLmChatSession::executeStreaming(
    const runtime::RuntimeRequest& request) {
  if (!request.listener) return nullptr;
  if (!engine_) return nullptr;

  // Preprocess on the caller thread — strip unavailable modalities and apply
  // KV budget policy. Any metadata (truncation, stripped-modality counts)
  // is sent as a header chunk before the job is submitted to the scheduler.
  std::vector<ai::ChatMessage> effective_history = request.history;
  std::unordered_map<std::string, std::string> combined_meta;

  if (auto err = preprocessRequest(effective_history, combined_meta)) {
    auto it = err->metadata.find(MetadataKeys::ERROR);
    request.listener->on_error(it != err->metadata.end()
                                   ? it->second
                                   : "Preprocessing failed");
    return nullptr;
  }

  if (!LiteRtLmMultimodalMapping::finalTurnHasProcessableContent(effective_history)) {
    const bool audio_strip_continue =
        combined_meta.count(MetadataKeys::STRIPPED_AUDIO_TURNS) > 0;
    if (!audio_strip_continue) {
      request.listener->on_error(ai::ErrorMessages::ALL_MESSAGE_CONTENT_STRIPPED);
      return nullptr;
    }
  }

  // Register the streaming context before emitting the header chunk so
  // connector.cancel() from an early on_chunk callback can reach the context
  // even before the scheduler worker starts the job.
  auto context = std::make_shared<LiteRtLmStreamingContext>(request.listener);
  {
    std::lock_guard<std::mutex> lock(active_context_mutex_);
    active_context_ = context;
  }

  if (!combined_meta.empty()) {
    ai::StreamingChunk header;
    header.index = 0;
    header.metadata = combined_meta;
    context->emit_chunk(std::move(header));
  }

  if (context->is_terminated()) {
    return nullptr;
  }

  // Resolve session-level QoS for scheduler bucket placement.
  runtime::SchedulerPriorityTier qos = request.qos;
  if (qos == runtime::SchedulerPriorityTier::NORMAL && !request.sessionId.empty()) {
    auto logical = runtime::RuntimeHost::instance().sessions().getSession(
        request.sessionId);
    if (logical) {
      qos = logical->executionPriority();
    }
  }

  auto job = std::make_shared<StreamingInferenceJob>(
      shared_from_this(), context, std::move(effective_history), request.settings);
  job->setQoS(qos);
  return job;
}

std::optional<ai::InferenceResult> LiteRtLmChatSession::applyBudgetPolicy(
    std::vector<ai::ChatMessage>& history,
    std::unordered_map<std::string, std::string>& meta) const {
  using Policy = ai::AiHistoryOverflowPolicy;
  const auto cfg = effectiveConfig();
  const auto caps = engine_->modelCapabilities();
  const int budget = runtime::TokenBudgetEstimator::effectiveBudget(
      cfg.maxHistoryTokens, caps.contextWindowTokens);
  const auto policy = cfg.historyOverflowPolicy;

  if (policy == Policy::STOP) {
    int current = runtime::TokenBudgetEstimator::estimatePrefill(history);
    if (current > budget) {
      ai::InferenceResult r;
      r.finish_reason = ai::FinishReason::OTHER;
      r.metadata[MetadataKeys::ERROR] = ai::ErrorMessages::KV_CACHE_BUDGET_EXCEEDED;
      return r;
    }
    return std::nullopt;
  }

  runtime::TruncationResult res;
  if (policy == Policy::TRUNCATE_MIDDLE) {
    res = runtime::HistoryTruncator::truncateMiddle(history, budget);
  } else if (policy == Policy::ROLLING_WINDOW) {
    res = runtime::HistoryTruncator::rollingWindow(history, budget);
  }
  if (res.wasTruncated) {
    history = std::move(res.history);
    meta[MetadataKeys::TRUNCATED] = MetadataValues::VALUE_TRUE;
  }
  return std::nullopt;
}

std::optional<ai::InferenceResult> LiteRtLmChatSession::preprocessRequest(
    std::vector<ai::ChatMessage>& effective_history,
    std::unordered_map<std::string, std::string>& meta) const {
  if (!engine_) return std::nullopt;
  const auto cfg = effectiveConfig();
  const bool vision_ok = cfg.enableVision && engine_->visionAvailable();
  const bool audio_ok = cfg.enableAudio && engine_->audioAvailable();

  auto strip = stripUnavailableModalities(effective_history, vision_ok, audio_ok);
  effective_history = std::move(strip.history);
  for (auto& [k, v] : strip.meta) {
    meta[k] = std::move(v);
  }
  if (strip.error) {
    return strip.error;
  }

  if (auto err = applyBudgetPolicy(effective_history, meta)) return err;
  return std::nullopt;
}

runtime::RuntimeResponse LiteRtLmChatSession::execute(
    const runtime::RuntimeRequest& request) {
  // Propagate session-level QoS if not already set by the caller.
  runtime::RuntimeRequest req_with_qos = request;
  if (req_with_qos.qos == runtime::SchedulerPriorityTier::NORMAL &&
      !request.sessionId.empty()) {
    auto logical = runtime::RuntimeHost::instance().sessions().getSession(
        request.sessionId);
    if (logical) {
      req_with_qos.qos = logical->executionPriority();
    }
  }

  std::vector<ai::ChatMessage> effective_history = req_with_qos.history;
  std::unordered_map<std::string, std::string> combined_meta = req_with_qos.metadata;

  if (auto err = preprocessRequest(effective_history, combined_meta)) {
    runtime::RuntimeResponse res;
    res.sessionId = req_with_qos.sessionId;
    res.result = std::move(*err);
    return res;
  }

  if (!LiteRtLmMultimodalMapping::finalTurnHasProcessableContent(effective_history)) {
    const bool audio_strip_continue =
        combined_meta.count(MetadataKeys::STRIPPED_AUDIO_TURNS) > 0;
    if (!audio_strip_continue) {
      runtime::RuntimeResponse res;
      res.sessionId = req_with_qos.sessionId;
      res.result = errorResult(ai::ErrorMessages::ALL_MESSAGE_CONTENT_STRIPPED);
      for (const auto& kv : combined_meta) {
        res.result.metadata[kv.first] = kv.second;
      }
      return res;
    }
  }

  auto result = run_cancellable_completion(
      effective_history, req_with_qos.settings, req_with_qos.cancellation);
  for (const auto& kv : combined_meta) {
    result.metadata[kv.first] = kv.second;
  }
  runtime::RuntimeResponse res;
  res.sessionId = req_with_qos.sessionId;
  res.result = std::move(result);
  return res;
}

runtime::EmbeddingResult LiteRtLmChatSession::executeEmbedding(
    const runtime::RuntimeRequest& /*request*/) {
  return runtime::EmbeddingResult::failure(
      "[LiteRtLmSession] executeEmbedding called on ChatSession. "
      "LiteRT backend does not support embeddings. Ensure adapter reports supports_embeddings=false.");
}

void LiteRtLmChatSession::cancel() {
  cancel_active_stream();
}

void LiteRtLmChatSession::cancel_active_stream() {
  std::shared_ptr<LiteRtLmStreamingContext> running;
  std::shared_ptr<LiteRtLmStreamingContext> latest;
  std::shared_ptr<runtime::CancellationScope> blocking;
  {
    std::lock_guard<std::mutex> lock(active_context_mutex_);
    blocking = sync_scope_.lock();
    running = running_context_.lock();
    latest = active_context_.lock();
  }
  if (blocking) blocking->cancel();
  if (running) cancel_stream(running);
  if (latest && latest != running) cancel_stream(latest);
}

void LiteRtLmChatSession::cancel_stream(
    const std::shared_ptr<LiteRtLmStreamingContext>& context) {
  if (!context || context->is_terminated()) return;

  // Read before cancel(): ending the stream lets the next one start.
  bool is_running = false;
  {
    std::lock_guard<std::mutex> lock(active_context_mutex_);
    is_running = running_context_.lock() == context;
  }
  std::shared_ptr<::litert::lm::Conversation> conv;
  if (is_running) {
    std::lock_guard<std::mutex> lock(mutex_);
    conv = conv_;
  }

  runtime::RuntimeHost::instance().diagnostics().log_event(
      "session.stream_cancelled", {{"source", "LiteRtLmChatSession"}});
  context->cancel();

  if (conv) {
    conv->CancelProcess();
  }
}

}  // namespace litekernel::litertlm

#endif  // LITEKERNEL_WITH_LITERTLM
