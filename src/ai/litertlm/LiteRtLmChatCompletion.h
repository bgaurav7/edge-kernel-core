#pragma once

#include "LiteRtLmEngine.h"

#include <optional>
#include <unordered_map>
#include <vector>

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmChatCompletion.h>

#include <memory>

namespace cortexkernel::litertlm {

#ifdef CK_WITH_LITERTLM
class LiteRtLmChatSession;

// Internal result of validateAndStripModalities — not IDL-exposed.
struct MultimodalValidationResult {
  // Effective history with unavailable-modality parts removed.
  std::vector<com::cortexswarm::cortexkernel::core::ChatMessage> history;
  // Strip counts merged into the final InferenceResult.metadata.
  // Keys: strippedVisionTurns, strippedAudioTurns, modalitiesStripped.
  std::unordered_map<std::string, std::string> meta;
  // Set on hard failure (e.g. malformed WAV for an audio part that will be processed).
  std::optional<com::cortexswarm::cortexkernel::core::InferenceResult> error;
};

// Pure function — testable without an engine instance.
// Copies history, strips parts whose modality executor is unavailable,
// and populates meta with what was removed.
// WAV format is validated only for audio parts that will actually be processed
// (audio_ok=true); parts that will be stripped are not validated.
MultimodalValidationResult stripUnavailableModalities(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
    bool vision_ok,
    bool audio_ok);
#endif

class LiteRtLmChatCompletion final
    : public com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmChatCompletion {
 public:
  struct Config {
    std::string modelId;
    EngineConfig engineConfig;
  };

  explicit LiteRtLmChatCompletion(const Config& config);
#ifdef CK_WITH_LITERTLM
  LiteRtLmChatCompletion(const Config& config, std::shared_ptr<LiteRtLmEngine> engine);
#endif
  ~LiteRtLmChatCompletion() override = default;

  std::string fetch_model_id() override;
  std::unordered_map<std::string, std::string> fetch_attributes() override;
  com::cortexswarm::cortexkernel::core::InferenceResult run_completion(
      const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
      const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings) override;
  void run_completion_streaming(
      const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
      const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings,
      const std::shared_ptr<com::cortexswarm::cortexkernel::core::StreamingListener>& listener)
      override;
  com::cortexswarm::cortexkernel::core::ModelInfo fetch_model_info() override;

 private:
  static com::cortexswarm::cortexkernel::core::InferenceResult errorResult(
      const std::string& message);

  Config config_;

#ifdef CK_WITH_LITERTLM
  // Thin wrapper: reads actual executor availability from engine_ and delegates
  // to the free function stripUnavailableModalities.
  MultimodalValidationResult validateAndStripModalities(
      const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history) const;

  // Applies the configured historyOverflowPolicy to history.
  // On STOP: returns an error InferenceResult (caller must return it immediately).
  // On TRUNCATE_MIDDLE/ROLLING_WINDOW: modifies history in-place and populates
  // meta with keys to merge into the final InferenceResult.metadata.
  // Returns nullopt when history is within budget (no action taken).
  std::optional<com::cortexswarm::cortexkernel::core::InferenceResult> applyBudgetPolicy(
      std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
      std::unordered_map<std::string, std::string>& meta) const;

  std::shared_ptr<LiteRtLmEngine> engine_;
  std::shared_ptr<LiteRtLmChatSession> session_;
#endif
};

}  // namespace cortexkernel::litertlm
