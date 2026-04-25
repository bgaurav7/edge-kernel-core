#pragma once

#include "LiteRtEngine.h"

#include <com/cortexswarm/cortexkernel/core/TextGenerationConnector.h>

namespace cortexkernel::litert {

class LiteRtTextGeneration final
    : public com::cortexswarm::cortexkernel::core::TextGenerationConnector {
 public:
  struct Config {
    std::string modelId;
    EngineConfig engineConfig;
  };

  explicit LiteRtTextGeneration(const Config& config);
  ~LiteRtTextGeneration() override = default;

  std::string fetch_model_id() override;
  std::unordered_map<std::string, std::string> fetch_attributes() override;
  com::cortexswarm::cortexkernel::core::InferenceResult run_generation(
      const std::string& prompt,
      const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings) override;
  void run_generation_streaming(
      const std::string& prompt,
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
