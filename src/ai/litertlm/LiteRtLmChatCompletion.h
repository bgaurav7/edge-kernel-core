#pragma once

#include <cortexkernel/core/ai/ChatCompletionConnector.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLmChatCompletion.h>

#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include "LiteRtLmEngine.h"
#include "ai/runtime/cancellation/CancellationScope.h"
#include "ai/runtime/connector/ConnectorRuntimeSession.h"

namespace runtime = ::cortexkernel::ai::runtime;

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
#ifdef CK_WITH_LITERTLM
class LiteRtLmChatSession;

// Internal result of validateAndStripModalities — not IDL-exposed.
struct MultimodalValidationResult {
  // Effective history with unavailable-modality parts removed.
  std::vector<ai::ChatMessage> history;
  // Strip counts merged into the final InferenceResult.metadata.
  // Keys: strippedVisionTurns, strippedAudioTurns, modalitiesStripped.
  std::unordered_map<std::string, std::string> meta;
  // Set on hard failure (e.g. malformed WAV for an audio part that will be
  // processed).
  std::optional<ai::InferenceResult> error;
};

// Pure function — testable without an engine instance.
// Copies history, strips parts whose modality executor is unavailable,
// and populates meta with what was removed.
// WAV format is validated only for audio parts that will actually be processed
// (audio_ok=true); parts that will be stripped are not validated.
MultimodalValidationResult stripUnavailableModalities(
    const std::vector<ai::ChatMessage>& history, bool vision_ok, bool audio_ok);
#endif

class LiteRtLmChatCompletion final
    : public ai::litertlm::LiteRtLmChatCompletion {
 public:
  struct Config {
    std::string modelId;
    EngineConfig engineConfig;
    // Optional agent-level CancellationScope. When set, this session joins the
    // agent's cancellation tree: calling agent_scope->cancel() cancels all
    // sessions that share this scope, including their in-flight inference jobs.
    std::shared_ptr<runtime::CancellationScope> agent_scope;
  };

  static std::shared_ptr<LiteRtLmChatCompletion> make_internal(
      const std::string& model_id, const ai::AiSettings& settings);

  // Deprecated: Use LiteRtLm::make_chat_completion() instead.
  // Direct construction bypasses factory backend validation — the returned
  // instance may have no backend session and will return error results from
  // all inference methods without indicating why at construction time.
  [[deprecated("Use LiteRtLm::make_chat_completion(). "
               "Direct construction bypasses backend validation.")]]
  explicit LiteRtLmChatCompletion(const Config& config);

  [[deprecated("Use LiteRtLm::make_chat_completion(). "
               "Direct construction bypasses backend validation.")]]
  LiteRtLmChatCompletion(const Config& config, const runtime::RuntimeRequest& request);

#ifdef CK_WITH_LITERTLM
  LiteRtLmChatCompletion(const Config& config,
                         std::shared_ptr<LiteRtLmEngine> engine);
#endif
  ~LiteRtLmChatCompletion() override;

  std::string fetch_model_id() override;
  std::unordered_map<std::string, std::string> fetch_attributes() override;
  ai::InferenceResult run_completion(
      const std::vector<ai::ChatMessage>& history,
      const ai::ExecutionSettings& settings) override;
  void run_completion_streaming(
      const std::vector<ai::ChatMessage>& history,
      const ai::ExecutionSettings& settings,
      const std::shared_ptr<ai::StreamingCallback>& listener) override;
  ai::ModelInfo fetch_model_info() override;
  void cancel() override;

  runtime::ConnectorRuntimeSession* session_ctx() const { return session_ctx_.get(); }

  // True when the orchestrator successfully attached a backend session at
  // construction time.  False means no capable backend was registered; all
  // inference calls will return error results.
  bool has_backend() const {
    if (!session_ctx_) return false;
    auto logical = session_ctx_->logical();
    return logical && logical->getBackendSession() != nullptr;
  }

 private:
  static ai::InferenceResult errorResult(const std::string& message);

  Config config_;
  // RAII session management (Phase 3 extraction).
  std::unique_ptr<runtime::ConnectorRuntimeSession> session_ctx_;

#ifdef CK_WITH_LITERTLM
  // Applies the configured historyOverflowPolicy to history.
  // On STOP: returns an error InferenceResult (caller must return it
  // immediately). On TRUNCATE_MIDDLE/ROLLING_WINDOW: modifies history in-place
  // and populates meta with keys to merge into the final
  // InferenceResult.metadata. Returns nullopt when history is within budget (no
  // action taken).
  std::optional<ai::InferenceResult> applyBudgetPolicy(
      std::vector<ai::ChatMessage>& history,
      std::unordered_map<std::string, std::string>& meta,
      const LiteRtLmEngine& engine) const;
#endif
};

}  // namespace cortexkernel::litertlm
