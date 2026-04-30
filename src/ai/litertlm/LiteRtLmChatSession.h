#pragma once

#ifdef CK_WITH_LITERTLM

#include "LiteRtChatMapping.h"
#include "LiteRtEngine.h"
#include "LiteRtEngineLease.h"
#include "LiteRtLmHistoryTracker.h"

#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>
#include <com/cortexswarm/cortexkernel/core/InferenceResult.h>
#include <com/cortexswarm/cortexkernel/core/StreamingListener.h>

#include "absl/status/status.h"
#include "runtime/conversation/conversation.h"
#include "runtime/proto/sampler_params.pb.h"

#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace cortexkernel::litertlm {

// Owns a single Conversation across multiple calls to reuse its KV-cache.
// diff() in LiteRtLmHistoryTracker decides whether to extend the current
// Conversation (EXTENSION) or recreate from scratch (FIRST_CALL/RECREATION).
//
// Thread safety: an internal mutex serialises all calls. Only one blocking or
// streaming inference can run at a time; callers block until it completes.
class LiteRtLmChatSession : public std::enable_shared_from_this<LiteRtLmChatSession> {
 public:
  explicit LiteRtLmChatSession(std::shared_ptr<LiteRtEngine> engine);

  LiteRtLmChatSession(const LiteRtLmChatSession&) = delete;
  LiteRtLmChatSession& operator=(const LiteRtLmChatSession&) = delete;

  com::cortexswarm::cortexkernel::core::InferenceResult run_completion(
      const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
      const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings);

  // Spawns a detached background thread that holds the internal mutex for the
  // full duration of the streaming call. Listener callbacks fire from that thread.
  void run_completion_streaming(
      const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
      const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings,
      std::shared_ptr<com::cortexswarm::cortexkernel::core::StreamingListener> listener);

  // Destroy the current Conversation and release the engine lease.
  void reset();

 private:
  struct SettingsSnapshot {
    float temperature = 0.0f;
    float top_p = 0.0f;
    int max_tokens = 0;
    std::size_t tools_fingerprint = 0;
    int tool_choice_mode = -1;
    std::string forced_tool_name;

    bool matches(
        const com::cortexswarm::cortexkernel::core::ExecutionSettings& s) const {
      return temperature == s.temperature && top_p == s.top_p &&
             max_tokens == s.max_tokens &&
             tools_fingerprint == fingerprintTools(s.tools) &&
             tool_choice_mode == toolChoiceMode(s.tool_choice) &&
             forced_tool_name == forcedToolName(s.tool_choice);
    }

    static std::size_t fingerprintTools(
        const std::vector<com::cortexswarm::cortexkernel::core::ToolDefinition>& tools);

    static int toolChoiceMode(
        const std::optional<com::cortexswarm::cortexkernel::core::ToolChoice>& tc);

    static std::string forcedToolName(
        const std::optional<com::cortexswarm::cortexkernel::core::ToolChoice>& tc);
  };

  absl::Status ensureLease();

  absl::Status recreateConversation(
      const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& preface,
      const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings);

  ::litert::lm::SessionConfig buildSessionConfig(
      const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings) const;

  com::cortexswarm::cortexkernel::core::ChatMessage responseToAssistantMessage(
      const ::litert::lm::Message& response) const;

  static com::cortexswarm::cortexkernel::core::InferenceResult errorResult(
      const std::string& message);

  std::shared_ptr<LiteRtEngine> engine_;
  std::optional<LiteRtEngineLease> lease_;
  std::unique_ptr<::litert::lm::Conversation> conv_;
  LiteRtLmHistoryTracker tracker_;
  SettingsSnapshot last_settings_;
  std::mutex mutex_;
};

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
