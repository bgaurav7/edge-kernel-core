#pragma once

#ifdef CK_WITH_LITERTLM

#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ExecutionSettings.h>
#include <cortexkernel/core/ai/InferenceResult.h>
#include <cortexkernel/core/ai/StreamingCallback.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "LiteRtLmChatMapping.h"
#include "LiteRtLmEngine.h"
#include "LiteRtLmEngineLease.h"
#include "ai/runtime/kv/HistoryPrefixTracker.h"
#include "LiteRtLmStreamingContext.h"
#include "absl/status/status.h"
#include "runtime/conversation/conversation.h"
#include "runtime/proto/sampler_params.pb.h"

namespace runtime = ::cortexkernel::ai::runtime;

#include "ai/runtime/interfaces/BackendInterfaces.h"

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;

class LiteRtLmChatSession
    : public std::enable_shared_from_this<LiteRtLmChatSession>,
      public ::cortexkernel::ai::runtime::IBackendSession {
 public:
  explicit LiteRtLmChatSession(std::shared_ptr<LiteRtLmEngine> engine);

  std::shared_ptr<LiteRtLmEngine> engine() const { return engine_; }

  LiteRtLmChatSession(const LiteRtLmChatSession&) = delete;
  LiteRtLmChatSession& operator=(const LiteRtLmChatSession&) = delete;

  ::cortexkernel::ai::runtime::RuntimeResponse execute(
      const ::cortexkernel::ai::runtime::RuntimeRequest& request) override;

  std::shared_ptr<::cortexkernel::ai::runtime::IInferenceJob> executeStreaming(
      const ::cortexkernel::ai::runtime::RuntimeRequest& request) override;

  void cancel() override;

  void reset() override;

 private:
  ai::InferenceResult run_completion(
      const std::vector<ai::ChatMessage>& history,
      const ai::ExecutionSettings& settings);

  void cancel_active_stream();

  struct SettingsSnapshot {
    float temperature = 0.0f;
    float top_p = 0.0f;
    int max_tokens = 0;
    std::size_t tools_fingerprint = 0;
    int tool_choice_mode = -1;
    std::string forced_tool_name;
    bool constrained_decoding_enabled = false;
    bool enable_thinking = false;

    bool matches(const ai::ExecutionSettings& s) const {
      return temperature == s.temperature && top_p == s.top_p &&
             max_tokens == s.max_tokens &&
             tools_fingerprint == fingerprintTools(s.tools) &&
             tool_choice_mode == toolChoiceMode(s.tool_choice) &&
             forced_tool_name == forcedToolName(s.tool_choice) &&
             constrained_decoding_enabled ==
                 s.constrained_decoding.has_value() &&
             enable_thinking == s.enable_thinking;
    }

    static std::size_t fingerprintTools(
        const std::vector<ai::ToolDefinition>& tools);

    static int toolChoiceMode(const std::optional<ai::ToolChoice>& tc);

    static std::string forcedToolName(const std::optional<ai::ToolChoice>& tc);
  };

  absl::Status ensureLease();

  absl::Status recreateConversation(const std::vector<ai::ChatMessage>& preface,
                                    const ai::ExecutionSettings& settings);

  ::litert::lm::SessionConfig buildSessionConfig(
      const ai::ExecutionSettings& settings, ai::AiModelFamily family) const;

  ai::ChatMessage responseToAssistantMessage(
      const ::litert::lm::Message& response) const;

  static ai::InferenceResult errorResult(const std::string& message);

  static bool responseContainsToolCall(const ::litert::lm::Message& response);

  std::shared_ptr<LiteRtLmEngine> engine_;
  std::optional<LiteRtLmEngineLease> lease_;
  std::optional<ai::AiModelFamily> cached_family_;
  std::unique_ptr<::litert::lm::Conversation> conv_;
  std::unique_ptr<::litert::lm::Conversation> pre_tool_snapshot_;
  runtime::HistoryPrefixTracker tracker_;
  SettingsSnapshot last_settings_;
  mutable std::mutex mutex_;
  std::atomic<bool> streaming_active_{false};
  std::atomic<uint64_t> session_gen_{0};
  std::mutex active_context_mutex_;
  std::weak_ptr<LiteRtLmStreamingContext> active_context_;
};

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
