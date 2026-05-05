#pragma once

#include "LiteRtLmEngine.h"

#include <optional>

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmChatCompletion.h>

#include <memory>

namespace cortexkernel::litertlm {

#ifdef CK_WITH_LITERTLM
class LiteRtLmChatSession;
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
  // Returns nullopt when validation passes, or an error result if the history
  // contains IMAGE/AUDIO content but the engine lacks the matching modality flag.
  std::optional<com::cortexswarm::cortexkernel::core::InferenceResult>
  validateMultimodalSupport(
      const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history) const;

  // Applies the configured historyOverflowPolicy to history.
  // On STOP: returns an error InferenceResult (caller must return it immediately).
  // On TRUNCATE_MIDDLE/ROLLING_WINDOW: modifies history in-place and populates
  // truncation_meta with keys to merge into the final InferenceResult.metadata.
  // Returns nullopt when history is within budget (no action taken).
  std::optional<com::cortexswarm::cortexkernel::core::InferenceResult> applyBudgetPolicy(
      std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
      std::unordered_map<std::string, std::string>& truncation_meta) const;

  std::shared_ptr<LiteRtLmEngine> engine_;
  std::shared_ptr<LiteRtLmChatSession> session_;
#endif
};

}  // namespace cortexkernel::litertlm
