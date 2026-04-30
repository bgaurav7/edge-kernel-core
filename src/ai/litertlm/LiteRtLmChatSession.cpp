#include "LiteRtLmChatSession.h"

#ifdef CK_WITH_LITERTLM

#include "LiteRtStreamingContext.h"

#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/FinishReason.h>
#include <com/cortexswarm/cortexkernel/core/ToolChoice.h>
#include <com/cortexswarm/cortexkernel/core/ToolChoiceMode.h>
#include <com/cortexswarm/cortexkernel/core/ToolDefinition.h>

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
    for (char c : t.name) {
      h ^= static_cast<std::size_t>(static_cast<unsigned char>(c)) +
            0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    }
  }
  return h;
}

LiteRtLmChatSession::LiteRtLmChatSession(std::shared_ptr<LiteRtEngine> engine)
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
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings) const {
  auto sc = ::litert::lm::SessionConfig::CreateDefault();
  if (settings.max_tokens > 0) sc.SetMaxOutputTokens(settings.max_tokens);
  if (settings.temperature > 0.0f) {
    sc.GetMutableSamplerParams().set_temperature(settings.temperature);
  }
  if (settings.top_p > 0.0f && settings.top_p <= 1.0f) {
    sc.GetMutableSamplerParams().set_p(settings.top_p);
    sc.GetMutableSamplerParams().set_k(resolveTopK(*lease_->engine()));
    sc.GetMutableSamplerParams().set_type(
        ::litert::lm::proto::SamplerParameters::TOP_P);
  }
  return sc;
}

absl::Status LiteRtLmChatSession::recreateConversation(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& preface,
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings) {
  conv_.reset();
  tracker_.reset();

  auto sc = buildSessionConfig(settings);
  auto preface_obj = BuildLiteRtPreface(preface, settings, preface.size());

  auto cfg = ::litert::lm::ConversationConfig::Builder()
                 .SetSessionConfig(sc)
                 .SetPreface(preface_obj)
                 .Build(*lease_->engine());
  if (!cfg.ok()) return cfg.status();

  auto conv = ::litert::lm::Conversation::Create(*lease_->engine(), *cfg);
  if (!conv.ok()) return conv.status();

  conv_ = std::move(*conv);
  last_settings_ = {settings.temperature, settings.top_p, settings.max_tokens,
                    SettingsSnapshot::fingerprintTools(settings.tools),
                    SettingsSnapshot::toolChoiceMode(settings.tool_choice),
                    SettingsSnapshot::forcedToolName(settings.tool_choice)};
  return absl::OkStatus();
}

com::cortexswarm::cortexkernel::core::ChatMessage
LiteRtLmChatSession::responseToAssistantMessage(
    const ::litert::lm::Message& response) const {
  namespace core = com::cortexswarm::cortexkernel::core;
  core::ContentPart cp;
  cp.type = core::ContentPartType::TEXT;
  if (response.contains("content")) {
    const auto& c = response["content"];
    cp.text = c.is_string() ? c.get<std::string>() : std::string{};
  } else {
    cp.text = std::string{};
  }
  core::ChatMessage msg;
  msg.role = core::ChatRole::ASSISTANT;
  msg.parts = {std::move(cp)};
  // Mirror MessageToInferenceResult metadata so the tracker stores the same
  // assistant message that the caller puts in history (preserving _tool_calls_json).
  auto inferResult = MessageToInferenceResult(response);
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

void LiteRtLmChatSession::reset() {
  std::lock_guard<std::mutex> lock(mutex_);
  conv_.reset();
  tracker_.reset();
  lease_.reset();
}

com::cortexswarm::cortexkernel::core::InferenceResult LiteRtLmChatSession::run_completion(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings) {
  std::lock_guard<std::mutex> lock(mutex_);

  if (auto s = ensureLease(); !s.ok()) {
    return errorResult(std::string(s.message()));
  }

  auto diff = tracker_.diff(history);
  // Force RECREATION when delivering a tool result. The model's stop token
  // (<start_function_response>) can appear in the accumulated response text and
  // end up in the internal LiteRT history, causing the diff computation to
  // render the assistant message with the stop token before tool_calls — the
  // opposite order from what is actually in the KV-cache.  Rebuilding from
  // scratch avoids this KV-cache ordering mismatch entirely.
  const bool lastIsTool = !history.empty() &&
                          history.back().role == com::cortexswarm::cortexkernel::core::ChatRole::TOOL;
  bool needRecreate = (diff.kind != PrefixDiffKind::EXTENSION) || !conv_ ||
                      !last_settings_.matches(settings) || lastIsTool;

  if (needRecreate) {
    std::vector<com::cortexswarm::cortexkernel::core::ChatMessage> preface;
    if (history.size() > 1) {
      preface.assign(history.begin(), history.end() - 1);
    }
    if (auto s = recreateConversation(preface, settings); !s.ok()) {
      return errorResult(std::string(s.message()));
    }
  }

  auto response = conv_->SendMessage(ToLiteRtMessage(history.back()));
  if (!response.ok()) {
    conv_.reset();
    tracker_.reset();
    return errorResult(std::string(response.status().message()));
  }

  auto asst = responseToAssistantMessage(*response);
  std::vector<com::cortexswarm::cortexkernel::core::ChatMessage> full = history;
  full.push_back(std::move(asst));
  tracker_.update(full);

  return MessageToInferenceResult(*response);
}

void LiteRtLmChatSession::run_completion_streaming(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings,
    std::shared_ptr<com::cortexswarm::cortexkernel::core::StreamingListener> listener) {
  auto context = std::make_shared<LiteRtStreamingContext>(listener);
  auto session = shared_from_this();

  std::thread([session, context, history, settings]() mutable {
    namespace core = com::cortexswarm::cortexkernel::core;

    std::lock_guard<std::mutex> lock(session->mutex_);

    if (auto s = session->ensureLease(); !s.ok()) {
      context->on_wait_complete(s);
      return;
    }

    auto diff = session->tracker_.diff(history);
    const bool lastIsTool = !history.empty() &&
                            history.back().role == core::ChatRole::TOOL;
    bool needRecreate = (diff.kind != PrefixDiffKind::EXTENSION) ||
                        !session->conv_ ||
                        !session->last_settings_.matches(settings) ||
                        lastIsTool;

    if (needRecreate) {
      std::vector<core::ChatMessage> preface;
      if (history.size() > 1) {
        preface.assign(history.begin(), history.end() - 1);
      }
      if (auto s = session->recreateConversation(preface, settings); !s.ok()) {
        context->on_wait_complete(s);
        return;
      }
    }

    if (context->is_cancelled()) return;

    auto accumulated = std::make_shared<std::string>();

    auto status = session->conv_->SendMessageAsync(
        ToLiteRtMessage(history.back()),
        [context, accumulated](absl::StatusOr<::litert::lm::Message> chunk) mutable {
          if (chunk.ok() && !chunk->empty() && chunk->contains("content")) {
            const auto& c = (*chunk)["content"];
            if (c.is_string()) *accumulated += c.get<std::string>();
          }
          context->on_litert_chunk(std::move(chunk));
        });

    if (!status.ok()) {
      session->conv_.reset();
      session->tracker_.reset();
      context->on_wait_complete(status);
      return;
    }

    auto wait_status = session->lease_->engine()->WaitUntilDone(
        absl::Seconds(session->engine_->config().waitTimeoutSeconds));

    if (wait_status.ok() && !context->is_cancelled()) {
      // Get the complete response from the conversation's history so we can
      // capture tool_calls metadata in the tracker (same as sync path).
      ::litert::lm::Message lastResponse;
      session->conv_->AccessHistory(
          [&lastResponse](const std::vector<::litert::lm::Message>& h) {
            if (!h.empty()) lastResponse = h.back();
          });
      core::ChatMessage asst = session->responseToAssistantMessage(lastResponse);
      auto full = history;
      full.push_back(std::move(asst));
      session->tracker_.update(full);
    } else {
      session->conv_.reset();
      session->tracker_.reset();
    }

    context->on_wait_complete(wait_status);
  }).detach();
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
