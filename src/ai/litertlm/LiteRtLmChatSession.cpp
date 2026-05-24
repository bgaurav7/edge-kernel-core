#include "LiteRtLmChatSession.h"

#include "LiteRtLmModelFamily.h"

#ifdef CK_WITH_LITERTLM

#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ContentPart.h>
#include <cortexkernel/core/ai/JsonKeys.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/MetadataValues.h>

#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"
#include "ai/runtime/interfaces/BackendInterfaces.h"
#include "ai/runtime/events/RuntimeEventBus.h"
#include "ai/runtime/kv/HistoryPrefixTracker.h"
#include <thread>

#include "LiteRtLmConstraintMapping.h"
#include "LiteRtLmGpuHealthState.h"
#include "LiteRtLmModelDefaults.h"
#include "LiteRtLmResponsePostProcessor.h"
#include "LiteRtLmStreamingContext.h"
#include "LiteRtLmUtils.h"
#include "absl/log/log.h"
#include "absl/time/time.h"

namespace runtime = ::cortexkernel::ai::runtime;

namespace cortexkernel::litertlm {

namespace {
using ai::MetadataKeys;
using ai::MetadataValues;

void syncTrackerFromLiteRtHistory(
    runtime::HistoryPrefixTracker& tracker,
    const std::vector<::litert::lm::Message>& msgs) {
  std::vector<std::string> dumpedMsgs;
  dumpedMsgs.reserve(msgs.size());
  for (const auto& msg : msgs) {
    dumpedMsgs.push_back(msg.dump());
  }
  tracker.syncFromLiteRtHistory(dumpedMsgs);
}

runtime::PrefixDiffResult diffTrackerWithLiteRtConversion(
    const runtime::HistoryPrefixTracker& tracker,
    const std::vector<ai::ChatMessage>& incoming) {
  std::vector<std::string> dumpedMsgs;
  dumpedMsgs.reserve(incoming.size());
  for (const auto& msg : incoming) {
    dumpedMsgs.push_back(ToLiteRtLmMessage(msg).dump());
  }
  return tracker.diffWithLiteRtConversion(incoming, dumpedMsgs);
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

absl::Status LiteRtLmChatSession::ensureLease() {
  if (!lease_.has_value()) {
    auto r = engine_->acquireLease();
    if (!r.ok()) return r.status();
    lease_ = std::move(*r);
  }
  return absl::OkStatus();
}

::litert::lm::SessionConfig LiteRtLmChatSession::buildSessionConfig(
    const ai::ExecutionSettings& settings, ai::AiModelFamily family) const {
  auto sc = ::litert::lm::SessionConfig::CreateDefault();
  if (settings.max_tokens > 0) sc.SetMaxOutputTokens(settings.max_tokens);

  // Family-specific sampler defaults: only applied when the caller passes 0
  // (meaning "no preference"). Model-metadata defaults remain active otherwise.
  const auto defaults = defaultsForFamily(family, settings.enable_thinking);

  if (settings.temperature > 0.0f) {
    sc.GetMutableSamplerParams().set_temperature(settings.temperature);
  } else if (defaults.temperature > 0.0f) {
    sc.GetMutableSamplerParams().set_temperature(defaults.temperature);
  }

  if (settings.top_p > 0.0f && settings.top_p <= 1.0f) {
    sc.GetMutableSamplerParams().set_p(settings.top_p);
    sc.GetMutableSamplerParams().set_k(resolveTopK(*lease_->engine()));
    sc.GetMutableSamplerParams().set_type(
        ::litert::lm::proto::SamplerParameters::TOP_P);
  } else if (defaults.topP > 0.0f) {
    sc.GetMutableSamplerParams().set_p(defaults.topP);
    sc.GetMutableSamplerParams().set_k(resolveTopK(*lease_->engine()));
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

  // Resolve effective model family once; cache for use in post-processing.
  const auto& cfg_engine = engine_->config();
  if (!cached_family_.has_value() ||
      cached_family_ == ai::AiModelFamily::AUTO) {
    ai::AiModelFamily family = cfg_engine.modelFamily;
    if (family == ai::AiModelFamily::AUTO) {
      family =
          ::cortexkernel::litertlm::detectModelFamily(cfg_engine.modelPath);
    }
    cached_family_ = family;
  }
  const ai::AiModelFamily family = *cached_family_;

  auto sc = buildSessionConfig(settings, family);
  auto preface_obj = BuildLiteRtLmPreface(preface, settings, preface.size());

  const bool supportsThinking =
      ::cortexkernel::litertlm::familySupportsThinking(family);
  if (settings.enable_thinking && !supportsThinking) {
    ABSL_LOG(WARNING) << "enable_thinking=true requested but model family "
                      << static_cast<int>(family)
                      << " does not support thinking mode; ignoring.";
  }
  const bool thinkingEnabled = settings.enable_thinking && supportsThinking;

  // For families whose Jinja template is gated on `enable_thinking` (Qwen3),
  // always inject the value so the template sees the variable as defined.
  // Injecting "false" causes the template to emit an empty <think>\n\n</think>
  // block that suppresses reasoning output; omitting the key entirely leaves
  // the variable undefined and thinking stays on regardless of the setting.
  if (::cortexkernel::litertlm::familyUsesThinkingTemplateVar(family)) {
    auto* jp = std::get_if<::litert::lm::JsonPreface>(&preface_obj);
    if (!jp) {
      return absl::InternalError(
          "Unexpected Preface variant type: cannot inject enable_thinking");
    }
    jp->extra_context[kExtraEnableThinking] =
        thinkingEnabled ? MetadataValues::VALUE_TRUE
                        : MetadataValues::VALUE_FALSE;
  }

  // Pre-fill only when there are actual preface messages (e.g. multiturn with
  // media). With an empty preface, setting true causes the GPU template engine
  // to lose the tools/extra_context by the time SendMessage is called,
  // producing "Failed to apply template: undefined value" on GPU backends.
  const bool prefillPreface = !preface.empty();
  auto builder = ::litert::lm::ConversationConfig::Builder()
                     .SetSessionConfig(sc)
                     .SetPreface(preface_obj)
                     .SetPrefillPrefaceOnInit(prefillPreface);
  if (settings.constrained_decoding.has_value()) {
    builder.SetEnableConstrainedDecoding(true).SetConstraintProviderConfig(
        ::litert::lm::LlGuidanceConfig{});
  }
  // Always configure the "thought" channel for thinking-capable families,
  // regardless of enable_thinking. This routes <think>…</think> tokens
  // out-of-band so they do NOT consume the user's max_tokens budget.
  // When enable_thinking=false, Qwen3-style models still emit an empty
  // <think>\n\n</think> prefix; the channel absorbs it silently.
  // When enable_thinking=true, reasoning is routed to the channel and
  // exposed via result.metadata[MetadataKeys::THINKING].
  if (::cortexkernel::litertlm::familySupportsThinking(family)) {
    std::string startToken, endToken;
    ::cortexkernel::litertlm::thinkingTokens(family, startToken, endToken);
    if (!startToken.empty()) {
      builder.SetChannels({::litert::lm::Channel{
          .channel_name = ai::JsonKeys::THOUGHT,
          .start = startToken,
          .end = endToken,
      }});
      // Prevent thinking tokens from accumulating in the KV cache across turns.
      builder.SetFilterChannelContentFromKvCache(true);
    }
  }

  auto conv_cfg = builder.Build(*lease_->engine());
  if (!conv_cfg.ok()) return conv_cfg.status();

  auto conv = ::litert::lm::Conversation::Create(*lease_->engine(), *conv_cfg);
  if (!conv.ok()) return conv.status();

  conv_ = std::move(*conv);
  
  runtime::RuntimeHost::instance().eventBus().publish({
      runtime::RuntimeEventType::SESSION_RECREATED,
      runtime::telemetry::kLiteRtLmChatSession,
      "Recreated Conversation from scratch"
  });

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
  // Mirror MessageToInferenceResult metadata so the tracker stores the same
  // assistant message that the caller puts in history (preserving toolCalls metadata).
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
  processGpuHealthState().recordInferenceGpuFailure(message);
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

bool LiteRtLmChatSession::reset() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (streaming_active_.load(std::memory_order_acquire)) {
    // WaitUntilDone is running against conv_ and lease_. The streaming thread
    // will reset/update them when it re-acquires the lock. Skip here.
    return false;
  }
  conv_.reset();
  pre_tool_snapshot_.reset();
  tracker_.reset();
  lease_.reset();
  return true;
}

ai::InferenceResult LiteRtLmChatSession::run_completion(
    const std::vector<ai::ChatMessage>& history,
    const ai::ExecutionSettings& settings) {
  std::lock_guard<std::mutex> lock(mutex_);

  if (streaming_active_.load(std::memory_order_acquire)) {
    return errorResult("streaming in progress; retry after completion");
  }

  if (auto s = ensureLease(); !s.ok()) {
    return errorResult(std::string(s.message()));
  }

  auto diff = diffTrackerWithLiteRtConversion(tracker_, history);
  bool needRecreate = (diff.kind != runtime::PrefixDiffKind::EXTENSION) || !conv_ ||
                      !last_settings_.matches(settings);

  if (!needRecreate) {
    // Send intermediate messages [0..N-2] to advance the KV-cache state.
    // The last message in diff.newMessages is the one we want a response to;
    // the earlier ones are context messages (e.g. tool results) that need to
    // be fed through SendMessage before the final user turn.
    for (std::size_t i = 0; i + 1 < diff.newMessages.size(); ++i) {
      auto r = conv_->SendMessage(ToLiteRtLmMessage(diff.newMessages[i]));
      if (!r.ok()) {
        const std::string err(r.status().message());
        const bool is_template_err =
            err.find("does not start with the previous") != std::string::npos ||
            err.find("template string") != std::string::npos;
        if (is_template_err && pre_tool_snapshot_) {
          // Restore the snapshot taken before the tool call and retry.
          conv_ = std::move(pre_tool_snapshot_);
          conv_->AccessHistory(
              [this](const std::vector<::litert::lm::Message>& msgs) {
                syncTrackerFromLiteRtHistory(tracker_, msgs);
              });
          r = conv_->SendMessage(ToLiteRtLmMessage(diff.newMessages[i]));
        }
        if (!r.ok()) {
          needRecreate = true;
          break;
        }
      }
      conv_->AccessHistory(
          [this](const std::vector<::litert::lm::Message>& msgs) {
            syncTrackerFromLiteRtHistory(tracker_, msgs);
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

  // Send the final message and generate a response.
  ::litert::lm::OptionalArgs sendArgs;
  sendArgs.decoding_constraint =
      ToLiteRtLmConstraintArg(settings.constrained_decoding);
  auto response = conv_->SendMessage(ToLiteRtLmMessage(history.back()),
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
            syncTrackerFromLiteRtHistory(tracker_, msgs);
          });
      ::litert::lm::OptionalArgs retryArgs;
      retryArgs.decoding_constraint =
          ToLiteRtLmConstraintArg(settings.constrained_decoding);
      response = conv_->SendMessage(ToLiteRtLmMessage(history.back()),
                                    std::move(retryArgs));
    }
    if (!response.ok()) {
      conv_.reset();
      tracker_.reset();
      pre_tool_snapshot_.reset();
      return errorResult(std::string(response.status().message()));
    }
  }

  // Sync tracker from LiteRT-LM's authoritative internal history.
  conv_->AccessHistory([this](const std::vector<::litert::lm::Message>& msgs) {
    syncTrackerFromLiteRtHistory(tracker_, msgs);
  });

  // Clone a CoW snapshot if a tool call was detected so we can recover
  // from template-string errors on the next round-trip.
  if (responseContainsToolCall(*response)) {
    auto clone = conv_->Clone();
    pre_tool_snapshot_ = clone.ok() ? std::move(*clone) : nullptr;
  } else {
    pre_tool_snapshot_.reset();
  }

  auto result = MessageToInferenceResult(*response);

  // Fallback: parse think blocks from raw text when the channel path didn't
  // fire (e.g. some GPU backends). Guard checks whether the channel already
  // populated thinking via MessageToInferenceResult.
  if (cached_family_.has_value() &&
      ::cortexkernel::litertlm::familySupportsThinking(*cached_family_) &&
      result.metadata.find(MetadataKeys::THINKING) == result.metadata.end()) {
    auto processed =
        LiteRtLmResponsePostProcessor::process(result.text, *cached_family_);
    result.text = std::move(processed.answer);
    if (!processed.thinking_content.empty()) {
      result.metadata[MetadataKeys::THINKING] =
          std::move(processed.thinking_content);
    }
  }

  // Don't expose thinking content when the caller did not request thinking
  // mode.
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
    // Phase 1: Setup — hold mutex to access/modify session state and start
    // async. Terminal callbacks (on_wait_complete → pre_terminate_fn) MUST run
    // only after releasing mutex_ — pre_terminate_fn re-acquires mutex_ and
    // would deadlock.
    uint64_t my_gen = 0;
    bool send_started = false;
    absl::Status setup_status = absl::OkStatus();
    {
      std::lock_guard<std::mutex> lock(session->mutex_);

      if (session->streaming_active_.load(std::memory_order_acquire)) {
        setup_status = absl::UnavailableError("streaming already in progress");
      } else {
        // Claim the streaming slot immediately so cancel_active_stream() works
        // during conversation setup / prefill (before the first token).
        my_gen =
            session->session_gen_.fetch_add(1, std::memory_order_acq_rel) + 1;
        session->streaming_active_.store(true, std::memory_order_release);
        {
          std::lock_guard<std::mutex> active_lock(
              session->active_context_mutex_);
          session->active_context_ = context;
        }
        context->set_pre_terminate_fn([s = session, my_gen]() {
          std::lock_guard<std::mutex> lock(s->mutex_);
          if (s->session_gen_.load(std::memory_order_acquire) == my_gen) {
            s->streaming_active_.store(false, std::memory_order_release);
            std::lock_guard<std::mutex> active_lock(
                s->active_context_mutex_);
            s->active_context_.reset();
          }
        });

        if (auto s = session->ensureLease(); !s.ok()) {
          setup_status = s;
        }

        if (setup_status.ok()) {
          auto diff = diffTrackerWithLiteRtConversion(session->tracker_, history);
          // Streaming only handles the simple +1 case; if there are multiple
          // new messages (e.g. tool result + user follow-up in one shot) we
          // recreate.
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

        if (setup_status.ok() && context->is_cancelled()) {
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

    if (!send_started || context->is_cancelled()) {
      setState(runtime::RequestState::CANCELLED);
      context->on_wait_complete(absl::CancelledError("streaming cancelled"));
      return;
    }
    // Lock released — WaitUntilDone runs without blocking other callers.
    setState(runtime::RequestState::STREAMING);

    // Phase 2: Wait for inference to complete (no mutex held).
    auto wait_status = session->lease_->engine()->WaitUntilDone(
        absl::Seconds(session->engine_->config().waitTimeoutSeconds));

    if (!wait_status.ok()) {
        setState(runtime::RequestState::FAILED);
    }

    // Phase 3: Sync state after WaitUntilDone — re-acquire mutex.
    // streaming_active_ was already cleared by pre_terminate_fn before the
    // listener was notified. Skip state update entirely if a newer call has
    // taken ownership of conv_/tracker_ (gen mismatch).
    {
      std::lock_guard<std::mutex> lock(session->mutex_);
      if (session->session_gen_.load(std::memory_order_acquire) == my_gen) {
        // Ensure streaming_active_ is cleared even if pre_terminate_fn_ ran via
        // the on_wait_complete safety-net path (no prior chunk callback).
        session->streaming_active_.store(false, std::memory_order_release);

        if (wait_status.ok() && !context->is_cancelled()) {
          // Sync tracker from LiteRT-LM's authoritative internal history.
          session->conv_->AccessHistory(
              [s = session](const std::vector<::litert::lm::Message>& msgs) {
                syncTrackerFromLiteRtHistory(s->tracker_, msgs);
              });
        } else {
          session->conv_.reset();
          session->tracker_.reset();
          session->pre_tool_snapshot_.reset();
        }
      }
    }

    context->on_wait_complete(wait_status);
  }

  void cancel() override {
    session->cancel_active_stream();
  }

 private:
  std::shared_ptr<LiteRtLmChatSession> session;
  std::shared_ptr<LiteRtLmStreamingContext> context;
  std::vector<ai::ChatMessage> history;
  ai::ExecutionSettings settings;
};

void LiteRtLmChatSession::run_completion_streaming(
    const std::vector<ai::ChatMessage>& history,
    const ai::ExecutionSettings& settings,
    std::shared_ptr<ai::StreamingCallback> listener) {
  runtime::RuntimeRequest request;
  request.history = history;
  request.settings = settings;
  request.listener = std::move(listener);
  
  auto job = executeStreaming(request);
  if (job) {
    if (!runtime::RuntimeHost::instance().scheduler().submit(std::move(job))) {
      request.listener->on_error("Request rejected by admission control: queue full");
    }
  }
}

std::shared_ptr<::cortexkernel::ai::runtime::IInferenceJob> LiteRtLmChatSession::executeStreaming(
    const ::cortexkernel::ai::runtime::RuntimeRequest& request) {
  if (!request.listener) return nullptr;
  auto context = std::make_shared<LiteRtLmStreamingContext>(request.listener);
  return std::make_shared<StreamingInferenceJob>(
      shared_from_this(), context, request.history, request.settings);
}

::cortexkernel::ai::runtime::RuntimeResponse LiteRtLmChatSession::execute(
    const ::cortexkernel::ai::runtime::RuntimeRequest& request) {
  auto result = run_completion(request.history, request.settings);
  for (const auto& kv : request.metadata) {
    result.metadata[kv.first] = kv.second;
  }
  ::cortexkernel::ai::runtime::RuntimeResponse res;
  res.sessionId = request.sessionId;
  res.result = std::move(result);
  return res;
}

void LiteRtLmChatSession::cancel_active_stream() {
  std::shared_ptr<LiteRtLmStreamingContext> ctx;
  {
    // Match setup lock order: mutex_ then active_context_mutex_
    std::lock_guard<std::mutex> lock(mutex_);
    {
      std::lock_guard<std::mutex> lock(active_context_mutex_);
      ctx = active_context_.lock();
    }

    if (ctx) {
      runtime::RuntimeHost::instance().eventBus().publish({
          runtime::RuntimeEventType::CANCELLATION,
          runtime::telemetry::kLiteRtLmChatSession,
          "Stream cancelled"
      });

      if (conv_) {
        conv_->CancelProcess();
      }
    }
  }

  if (ctx) {
    // Must run outside mutex_ because ctx->cancel() invokes pre_terminate_fn
    // which re-acquires mutex_, causing a deadlock if held here.
    ctx->cancel();
  }
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
