#pragma once

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmChatMapping.h"
#include "LiteRtLmEngine.h"
#include "LiteRtLmEngineLease.h"
#include "LiteRtLmHistoryTracker.h"
#include "LiteRtLmModelFamily.h"
#include "LiteRtLmStreamingContext.h"

#include <cortexkernel/core/ChatMessage.h>
#include <cortexkernel/core/ExecutionSettings.h>
#include <cortexkernel/core/InferenceResult.h>
#include <cortexkernel/core/StreamingListener.h>

#include "absl/status/status.h"
#include "runtime/conversation/conversation.h"
#include "runtime/proto/sampler_params.pb.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace cortexkernel::litertlm {

// Owns a single Conversation across multiple calls to reuse its KV-cache.
// diffWithLiteRtConversion() in LiteRtLmHistoryTracker decides whether to
// extend the current Conversation (EXTENSION) or recreate from scratch
// (FIRST_CALL/RECREATION).
//
// Thread safety: mutex_ serialises access to conv_, tracker_, lease_, and
// last_settings_. Streaming calls narrow the lock to setup + SendMessageAsync
// and release it before WaitUntilDone; streaming_active_ prevents concurrent
// run_completion or reset during the wait phase.
class LiteRtLmChatSession : public std::enable_shared_from_this<LiteRtLmChatSession> {
 public:
  explicit LiteRtLmChatSession(std::shared_ptr<LiteRtLmEngine> engine);

  LiteRtLmChatSession(const LiteRtLmChatSession&) = delete;
  LiteRtLmChatSession& operator=(const LiteRtLmChatSession&) = delete;

  cortexkernel::core::InferenceResult run_completion(
      const std::vector<cortexkernel::core::ChatMessage>& history,
      const cortexkernel::core::ExecutionSettings& settings);

  // Spawns a detached background thread. Mutex held for setup + SendMessageAsync
  // only; released before WaitUntilDone. Listener callbacks fire from that thread.
  void run_completion_streaming(
      const std::vector<cortexkernel::core::ChatMessage>& history,
      const cortexkernel::core::ExecutionSettings& settings,
      std::shared_ptr<cortexkernel::core::StreamingListener> listener);

  // Destroy the current Conversation and release the engine lease.
  // Returns false (no-op) if a streaming call is still waiting on WaitUntilDone.
  bool reset();

  // Best-effort cancel of the in-flight streaming call, if any.
  // No-op if idle. Thread-safe.
  void cancel_active_stream();

 private:
  struct SettingsSnapshot {
    float temperature = 0.0f;
    float top_p = 0.0f;
    int max_tokens = 0;
    std::size_t tools_fingerprint = 0;
    int tool_choice_mode = -1;
    std::string forced_tool_name;
    bool constrained_decoding_enabled = false;
    bool enable_thinking = false;

    bool matches(
        const cortexkernel::core::ExecutionSettings& s) const {
      return temperature == s.temperature && top_p == s.top_p &&
             max_tokens == s.max_tokens &&
             tools_fingerprint == fingerprintTools(s.tools) &&
             tool_choice_mode == toolChoiceMode(s.tool_choice) &&
             forced_tool_name == forcedToolName(s.tool_choice) &&
             constrained_decoding_enabled == s.constrained_decoding.has_value() &&
             enable_thinking == s.enable_thinking;
    }

    static std::size_t fingerprintTools(
        const std::vector<cortexkernel::core::ToolDefinition>& tools);

    static int toolChoiceMode(
        const std::optional<cortexkernel::core::ToolChoice>& tc);

    static std::string forcedToolName(
        const std::optional<cortexkernel::core::ToolChoice>& tc);
  };

  absl::Status ensureLease();

  absl::Status recreateConversation(
      const std::vector<cortexkernel::core::ChatMessage>& preface,
      const cortexkernel::core::ExecutionSettings& settings);

  ::litert::lm::SessionConfig buildSessionConfig(
      const cortexkernel::core::ExecutionSettings& settings,
      LiteRtLmModelFamily family) const;

  cortexkernel::core::ChatMessage responseToAssistantMessage(
      const ::litert::lm::Message& response) const;

  static cortexkernel::core::InferenceResult errorResult(
      const std::string& message);

  // Returns true if the LiteRT-LM response contains at least one tool call.
  static bool responseContainsToolCall(const ::litert::lm::Message& response);

  std::shared_ptr<LiteRtLmEngine> engine_;
  std::optional<LiteRtLmEngineLease> lease_;
  std::optional<LiteRtLmModelFamily> cached_family_;
  std::unique_ptr<::litert::lm::Conversation> conv_;
  // CoW snapshot of conv_ captured immediately after a tool-call response.
  // Restored if the subsequent SendMessage fails with a template error,
  // avoiding a full recreateConversation() in the common case.
  std::unique_ptr<::litert::lm::Conversation> pre_tool_snapshot_;
  LiteRtLmHistoryTracker tracker_;
  SettingsSnapshot last_settings_;
  mutable std::mutex mutex_;
  // True between SendMessageAsync return and streaming_active_ clearance.
  // Cleared by LiteRtLmStreamingContext::pre_terminate_fn_ just before the
  // listener's on_complete/on_error fires, so callers never see the flag still
  // set when they wake from their latch.
  std::atomic<bool> streaming_active_{false};
  // Monotonically increasing; incremented each time a new streaming call
  // commits (i.e. SendMessageAsync succeeds). Used by Phase 3 cleanup to
  // detect whether a newer call has taken ownership of conv_/tracker_ before
  // the old call's WaitUntilDone returns.
  std::atomic<uint64_t> session_gen_{0};
  // Weak reference to the active streaming context. Set under active_context_mutex_ as soon as
  // a streaming call is claimed (before setup/prefill); cleared by
  // pre_terminate_fn before listener wakes.
  // cancel_active_stream() locks active_context_mutex_ temporarily to safely lock the weak_ptr,
  // allowing cancel to interrupt Phase 1 setup without waiting on the main session mutex_.
  std::mutex active_context_mutex_;
  std::weak_ptr<LiteRtLmStreamingContext> active_context_;
};

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
