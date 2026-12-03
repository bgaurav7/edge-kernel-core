#pragma once

#ifdef EDGEKERNEL_WITH_LITERTLM
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "LiteRtLmEngine.h"
#include "LiteRtLmStreamingContext.h"
#include "absl/status/status.h"
#include "ai/runtime/cancellation/CancellationScope.h"
#include "ai/runtime/interfaces/BackendInterfaces.h"
#include "ai/runtime/kv/HistoryPrefixTracker.h"
#include "runtime/conversation/conversation.h"
#include "runtime/proto/sampler_params.pb.h"

namespace runtime = ::edgekernel::ai::runtime;

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;

class LiteRtLmStreamingContext;

class LiteRtLmChatSession
    : public std::enable_shared_from_this<LiteRtLmChatSession>,
      public runtime::IBackendSession {
 public:
  explicit LiteRtLmChatSession(std::shared_ptr<LiteRtLmEngine> engine);

  // Apply AiSettings-derived fields that are not part of the pooled engine load
  // (history budget policy, modality enable flags).
  void applyConnectorConfig(const EngineConfig& config);

  std::shared_ptr<LiteRtLmEngine> engine() const { return engine_; }

  LiteRtLmChatSession(const LiteRtLmChatSession&) = delete;
  LiteRtLmChatSession& operator=(const LiteRtLmChatSession&) = delete;

  runtime::RuntimeResponse execute(
      const runtime::RuntimeRequest& request) override;

  std::shared_ptr<runtime::IInferenceJob> executeStreaming(
      const runtime::RuntimeRequest& request) override;

  runtime::EmbeddingResult executeEmbedding(
      const runtime::RuntimeRequest& request) override;

  void reset() override;
  void cancel() override;

  // Internal helpers for cancellation.
  // Cancels the running blocking call or stream and the last queued stream.
  void cancel_active_stream();
  // Cancels one stream, and stops the model only if that stream is running.
  void cancel_stream(const std::shared_ptr<LiteRtLmStreamingContext>& context);

  friend class LiteRtLmStreamingContext;
  friend class StreamingInferenceJob;

  bool isStreamingActive() const;
  bool tryBeginStreaming(uint64_t& out_generation);
  void endStreamingIfGeneration(uint64_t generation);
  void clearStreamingIfGeneration(uint64_t generation);

 private:
  // Runs one blocking completion, stopping the model if the scope is
  // cancelled. The scope may be null.
  ai::InferenceResult run_cancellable_completion(
      const std::vector<ai::ChatMessage>& history,
      const ai::ExecutionSettings& settings,
      std::shared_ptr<runtime::CancellationScope> scope);

  // conv_->SendMessage, refused once the current request is cancelled.
  absl::StatusOr<::litert::lm::Message> send_blocking(
      const ::litert::lm::Message& message,
      ::litert::lm::OptionalArgs args = {});

  ai::InferenceResult run_completion(
      const std::vector<ai::ChatMessage>& history,
      const ai::ExecutionSettings& settings);

  // LiteRT-specific preprocessing before inference.
  // Strips modalities the engine does not support and applies KV budget policy.
  // Returns an error result if the request cannot proceed, nullopt otherwise.
  // Mutates effective_history in place and populates meta with diagnostic keys.
  std::optional<ai::InferenceResult> preprocessRequest(
      std::vector<ai::ChatMessage>& effective_history,
      std::unordered_map<std::string, std::string>& meta) const;

  std::optional<ai::InferenceResult> applyBudgetPolicy(
      std::vector<ai::ChatMessage>& history,
      std::unordered_map<std::string, std::string>& meta) const;

  EngineConfig effectiveConfig() const;

  ::litert::lm::SessionConfig buildSessionConfig(
      const ai::ExecutionSettings& settings, ai::AiModelFamily family) const;

  absl::Status recreateConversation(const std::vector<ai::ChatMessage>& preface,
                                    const ai::ExecutionSettings& settings);

  ai::ChatMessage responseToAssistantMessage(
      const ::litert::lm::Message& response) const;

  static ai::InferenceResult errorResult(const std::string& message);
  static bool responseContainsToolCall(const ::litert::lm::Message& response);

  struct SettingsSnapshot {
    float temperature = 0.0f;
    float top_p = 0.0f;
    int max_tokens = 0;
    std::size_t tools_hash = 0;
    int tool_choice_mode = -1;
    std::string forced_tool_name;
    bool constrained = false;
    bool thinking = false;

    bool matches(const ai::ExecutionSettings& s) const {
      return temperature == s.temperature && top_p == s.top_p &&
             max_tokens == s.max_tokens &&
             tools_hash == fingerprintTools(s.tools) &&
             tool_choice_mode == toolChoiceMode(s.tool_choice) &&
             forced_tool_name == forcedToolName(s.tool_choice) &&
             constrained == s.constrained_decoding.has_value() &&
             thinking == s.enable_thinking;
    }

    static int toolChoiceMode(const std::optional<ai::ToolChoice>& tc);
    static std::string forcedToolName(const std::optional<ai::ToolChoice>& tc);
    static std::size_t fingerprintTools(
        const std::vector<ai::ToolDefinition>& tools);
    static void mixHash(std::size_t& h, std::size_t v) {
      h ^= v + 0x9e3779b9 + (h << 6) + (h >> 2);
    }
  };

  std::shared_ptr<LiteRtLmEngine> engine_;
  std::optional<EngineConfig> connector_config_;
  std::mutex mutex_;
  // One blocking call at a time, so each has its own sync_scope_.
  std::mutex blocking_mutex_;
  // Shared so that a cancel can use it while the worker replaces it.
  std::shared_ptr<::litert::lm::Conversation> conv_;
  std::unique_ptr<::litert::lm::Conversation> pre_tool_snapshot_;
  bool pending_tool_result_ = false;

  std::unique_ptr<runtime::HistoryPrefixTracker> tracker_;
  size_t tracked_kv_bytes_ = 0;

  SettingsSnapshot last_settings_;
  std::optional<ai::AiModelFamily> cached_family_;
  std::atomic<bool> streaming_active_{false};
  std::atomic<uint64_t> session_gen_{0};

  std::weak_ptr<LiteRtLmStreamingContext> active_context_;
  std::mutex active_context_mutex_;
  // The context the model is generating for. Guarded by active_context_mutex_.
  std::weak_ptr<LiteRtLmStreamingContext> running_context_;
  // The blocking call in progress. Guarded by active_context_mutex_, because
  // run_completion holds mutex_ while the model generates.
  std::weak_ptr<runtime::CancellationScope> sync_scope_;
  std::shared_ptr<::litert::lm::Conversation> sync_conv_;
};

}  // namespace edgekernel::litertlm
#endif
