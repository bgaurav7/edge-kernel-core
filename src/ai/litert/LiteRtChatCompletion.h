#pragma once

#include "LiteRtEngine.h"

#include <com/cortexswarm/cortexkernel/core/ChatCompletionConnector.h>

#include <memory>

namespace cortexkernel::litert {

class LiteRtChatCompletion final
    : public com::cortexswarm::cortexkernel::core::ChatCompletionConnector {
 public:
  struct Config {
    std::string modelId;
    EngineConfig engineConfig;
  };

  explicit LiteRtChatCompletion(const Config& config);
  ~LiteRtChatCompletion() override = default;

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
#ifdef CORTEX_WITH_LITERT_LM
  std::shared_ptr<LiteRtEngine> engine_;
#endif
};

}  // namespace cortexkernel::litert
