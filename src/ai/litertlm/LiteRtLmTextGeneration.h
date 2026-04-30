#pragma once

#include "LiteRtLmEngine.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmTextGeneration.h>

namespace cortexkernel::litertlm {

class LiteRtLmTextGeneration final
    : public com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmTextGeneration {
 public:
  struct Config {
    std::string modelId;
    EngineConfig engineConfig;
  };

  explicit LiteRtLmTextGeneration(const Config& config);
  ~LiteRtLmTextGeneration() override = default;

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
#ifdef CK_WITH_LITERTLM
  std::shared_ptr<LiteRtLmEngine> engine_;
#endif
};

}  // namespace cortexkernel::litertlm
