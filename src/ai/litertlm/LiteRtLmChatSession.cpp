#include "LiteRtLmChatSession.h"

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmConstraintMapping.h"
#include "LiteRtLmModelDefaults.h"
#include "LiteRtLmModelFamily.h"
#include "LiteRtLmResponsePostProcessor.h"
#include "LiteRtLmStreamingContext.h"
#include "LiteRtLmUtils.h"

#include "absl/log/log.h"

#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/FinishReason.h>
#include <com/cortexswarm/cortexkernel/core/ToolChoice.h>
#include <com/cortexswarm/cortexkernel/core/ToolChoiceMode.h>
#include <com/cortexswarm/cortexkernel/core/ToolDefinition.h>
#include <com/cortexswarm/cortexkernel/core/ToolParameter.h>
#include <com/cortexswarm/cortexkernel/core/ToolParameterType.h>

#include "absl/time/time.h"

#include <iostream>
#include <thread>

namespace cortexkernel::litertlm {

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

int LiteRtLmChatSession::SettingsSnapshot::toolChoiceMode(
    const std::optional<com::cortexswarm::cortexkernel::core::ToolChoice>& tc) {
  if (!tc.has_value()) return -1;
  return static_cast<int>(tc->mode);
}

std::string LiteRtLmChatSession::SettingsSnapshot::forcedToolName(
    const std::optional<com::cortexswarm::cortexkernel::core::ToolChoice>& tc) {
  if (!tc.has_value() || !tc->forced_tool_name.has_value()) return {};
  return *tc->forced_tool_name;
}

std::size_t LiteRtLmChatSession::SettingsSnapshot::fingerprintTools(
    const std::vector<com::cortexswarm::cortexkernel::core::ToolDefinition>& tools) {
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
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings,
    LiteRtLmModelFamily family) const {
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
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& preface,
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings) {
  conv_.reset();
  tracker_.reset();

  // Resolve effective model family once; cache for use in post-processing.
  const auto& cfg_engine = engine_->config();
  if (!cached_family_.has_value() || cached_family_ == LiteRtLmModelFamily::AUTO) {
    LiteRtLmModelFamily family = cfg_engine.modelFamily;
    if (family == LiteRtLmModelFamily::AUTO) {
      family = detectModelFamily(cfg_engine.modelPath);
    }
    cached_family_ = family;
  }
  const LiteRtLmModelFamily family = *cached_family_;

  auto sc = buildSessionConfig(settings, family);
  auto preface_obj = BuildLiteRtLmPreface(preface, settings, preface.size());

  const bool supportsThinking = familySupportsThinking(family);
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
  if (familyUsesThinkingTemplateVar(family)) {
    auto* jp = std::get_if<::litert::lm::JsonPreface>(&preface_obj);
    if (!jp) {
      return absl::InternalError(
          "Unexpected Preface variant type: cannot inject enable_thinking");
    }
    jp->extra_context["enable_thinking"] = thinkingEnabled ? "true" : "false";
  }

  // Pre-fill only when there are actual preface messages (e.g. multiturn with
  // media). With an empty preface, setting true causes the GPU template engine
  // to lose the tools/extra_context by the time SendMessage is called, producing
  // "Failed to apply template: undefined value" on GPU backends.
  const bool prefillPreface = !preface.empty();
  auto builder = ::litert::lm::ConversationConfig::Builder()
                     .SetSessionConfig(sc)
                     .SetPreface(preface_obj)
                     .SetPrefillPrefaceOnInit(prefillPreface);
  if (settings.constrained_decoding.has_value()) {
    builder.SetEnableConstrainedDecoding(true)
           .SetConstraintProviderConfig(::litert::lm::LlGuidanceConfig{});
  }
  // Always configure the "thought" channel for thinking-capable families,
  // regardless of enable_thinking. This routes <think>…</think> tokens
  // out-of-band so they do NOT consume the user's max_tokens budget.
  // When enable_thinking=false, Qwen3-style models still emit an empty
  // <think>\n\n</think> prefix; the channel absorbs it silently.
  // When enable_thinking=true, reasoning is routed to the channel and
  // exposed via result.metadata["thinking"].
  if (familySupportsThinking(family)) {
    std::string startToken, endToken;
    thinkingTokens(family, startToken, endToken);
    if (!startToken.empty()) {
      builder.SetChannels({::litert::lm::Channel{
          .channel_name = "thought",
          .start        = startToken,
          .end          = endToken,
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
  last_settings_ = {settings.temperature, settings.top_p, settings.max_tokens,
                    SettingsSnapshot::fingerprintTools(settings.tools),
                    SettingsSnapshot::toolChoiceMode(settings.tool_choice),
                    SettingsSnapshot::forcedToolName(settings.tool_choice),
                    settings.constrained_decoding.has_value(),
                    settings.enable_thinking};
  return absl::OkStatus();
}

com::cortexswarm::cortexkernel::core::ChatMessage
LiteRtLmChatSession::responseToAssistantMessage(
    const ::litert::lm::Message& response) const {
  namespace core = com::cortexswarm::cortexkernel::core;
  // Mirror MessageToInferenceResult metadata so the tracker stores the same
  // assistant message that the caller puts in history (preserving _tool_calls_json).
  auto inferResult = MessageToInferenceResult(response);
  core::ContentPart cp;
  cp.type = core::ContentPartType::TEXT;
  cp.text = inferResult.text;
  core::ChatMessage msg;
  msg.role = core::ChatRole::ASSISTANT;
  msg.parts = {std::move(cp)};
  msg.metadata = std::move(inferResult.metadata);
  return msg;
}

com::cortexswarm::cortexkernel::core::InferenceResult LiteRtLmChatSession::errorResult(
    const std::string& message) {
  std::cerr << "[LiteRtLmSession] " << message << "\n";
  com::cortexswarm::cortexkernel::core::InferenceResult result;
  result.finish_reason = com::cortexswarm::cortexkernel::core::FinishReason::OTHER;
  result.metadata["error"] = message;
  return result;
}

bool LiteRtLmChatSession::responseContainsToolCall(
    const ::litert::lm::Message& response) {
  return response.contains("tool_calls") && !response["tool_calls"].empty();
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

com::cortexswarm::cortexkernel::core::InferenceResult LiteRtLmChatSession::run_completion(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings) {
  std::lock_guard<std::mutex> lock(mutex_);

  if (streaming_active_.load(std::memory_order_acquire)) {
    return errorResult("streaming in progress; retry after completion");
  }

  if (auto s = ensureLease(); !s.ok()) {
    return errorResult(std::string(s.message()));
  }

  auto diff = tracker_.diffWithLiteRtConversion(history);
  bool needRecreate = (diff.kind != PrefixDiffKind::EXTENSION) || !conv_ ||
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
          conv_->AccessHistory([this](const std::vector<::litert::lm::Message>& msgs) {
            tracker_.syncFromLiteRtHistory(msgs);
          });
          r = conv_->SendMessage(ToLiteRtLmMessage(diff.newMessages[i]));
        }
        if (!r.ok()) {
          needRecreate = true;
          break;
        }
      }
      conv_->AccessHistory([this](const std::vector<::litert::lm::Message>& msgs) {
        tracker_.syncFromLiteRtHistory(msgs);
      });
    }
  }

  if (needRecreate) {
    std::vector<com::cortexswarm::cortexkernel::core::ChatMessage> preface;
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
  sendArgs.decoding_constraint = ToLiteRtLmConstraintArg(settings.constrained_decoding);
  auto response = conv_->SendMessage(ToLiteRtLmMessage(history.back()), std::move(sendArgs));

  if (!response.ok()) {
    const std::string err(response.status().message());
    const bool is_template_err =
        err.find("does not start with the previous") != std::string::npos ||
        err.find("template string") != std::string::npos;
    if (is_template_err && pre_tool_snapshot_) {
      conv_ = std::move(pre_tool_snapshot_);
      conv_->AccessHistory([this](const std::vector<::litert::lm::Message>& msgs) {
        tracker_.syncFromLiteRtHistory(msgs);
      });
      ::litert::lm::OptionalArgs retryArgs;
      retryArgs.decoding_constraint = ToLiteRtLmConstraintArg(settings.constrained_decoding);
      response = conv_->SendMessage(ToLiteRtLmMessage(history.back()), std::move(retryArgs));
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
    tracker_.syncFromLiteRtHistory(msgs);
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

  // Fallback: strip think blocks from raw text when the channel path didn't
  // fire (some GPU backends). stripThinkBlocks is a no-op when the start token
  // is absent. Guard checks whether the channel already populated thinking.
  if (cached_family_.has_value() && familySupportsThinking(*cached_family_) &&
      result.metadata.find("thinking") == result.metadata.end()) {
    std::string startToken, endToken;
    thinkingTokens(*cached_family_, startToken, endToken);
    if (!startToken.empty()) {
      auto stripped = stripThinkBlocks(result.text, startToken, endToken);
      result.text = std::move(stripped.text);
      if (!stripped.thinking.empty()) {
        result.metadata["thinking"] = std::move(stripped.thinking);
      }
    }
  }

  // Don't expose thinking content when the caller did not request thinking mode.
  if (!settings.enable_thinking) {
    result.metadata.erase("thinking");
  }

  return result;
}

void LiteRtLmChatSession::run_completion_streaming(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings,
    std::shared_ptr<com::cortexswarm::cortexkernel::core::StreamingListener> listener) {
  auto context = std::make_shared<LiteRtLmStreamingContext>(listener);
  auto session = shared_from_this();

  std::thread([session, context, history, settings]() mutable {
    namespace core = com::cortexswarm::cortexkernel::core;

    // Phase 1: Setup — hold mutex to access/modify session state and start async.
    uint64_t my_gen = 0;
    {
      std::lock_guard<std::mutex> lock(session->mutex_);

      if (session->streaming_active_.load(std::memory_order_acquire)) {
        context->on_wait_complete(
            absl::UnavailableError("streaming already in progress"));
        return;
      }

      if (auto s = session->ensureLease(); !s.ok()) {
        context->on_wait_complete(s);
        return;
      }

      auto diff = session->tracker_.diffWithLiteRtConversion(history);
      // Streaming only handles the simple +1 case; if there are multiple new
      // messages (e.g. tool result + user follow-up in one shot) we recreate.
      bool needRecreate = (diff.kind != PrefixDiffKind::EXTENSION) ||
                          !session->conv_ ||
                          !session->last_settings_.matches(settings) ||
                          diff.newMessages.size() > 1;

      if (needRecreate) {
        std::vector<core::ChatMessage> preface;
        if (history.size() > 1) {
          preface.assign(history.begin(), history.end() - 1);
        }
        if (auto s = session->recreateConversation(preface, settings); !s.ok()) {
          context->on_wait_complete(s);
          return;
        }
        session->pre_tool_snapshot_.reset();
      }

      if (context->is_cancelled()) return;

      ::litert::lm::OptionalArgs asyncArgs;
      asyncArgs.decoding_constraint = ToLiteRtLmConstraintArg(settings.constrained_decoding);
      auto status = session->conv_->SendMessageAsync(
          ToLiteRtLmMessage(history.back()),
          [context](absl::StatusOr<::litert::lm::Message> chunk) mutable {
            context->on_litert_chunk(std::move(chunk));
          },
          std::move(asyncArgs));

      if (!status.ok()) {
        session->conv_.reset();
        session->tracker_.reset();
        context->on_wait_complete(status);
        return;
      }

      // Mark streaming active and capture generation. Register the
      // pre_terminate_fn while still under the mutex — before
      // SendMessageAsync's callback thread could conceivably fire — so
      // there is no window where fire_complete runs with no hook set.
      session->streaming_active_.store(true, std::memory_order_release);
      my_gen = session->session_gen_.fetch_add(1, std::memory_order_acq_rel) + 1;
      context->set_pre_terminate_fn([session, my_gen]() {
        std::lock_guard<std::mutex> lock(session->mutex_);
        // Only clear if we still own the session (no newer call started).
        if (session->session_gen_.load(std::memory_order_acquire) == my_gen) {
          session->streaming_active_.store(false, std::memory_order_release);
        }
      });
    }
    // Lock released — WaitUntilDone runs without blocking other callers.

    // Phase 2: Wait for inference to complete (no mutex held).
    auto wait_status = session->lease_->engine()->WaitUntilDone(
        absl::Seconds(session->engine_->config().waitTimeoutSeconds));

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
              [&session](const std::vector<::litert::lm::Message>& msgs) {
                session->tracker_.syncFromLiteRtHistory(msgs);
              });
        } else {
          session->conv_.reset();
          session->tracker_.reset();
          session->pre_tool_snapshot_.reset();
        }
      }
    }

    context->on_wait_complete(wait_status);
  }).detach();
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
