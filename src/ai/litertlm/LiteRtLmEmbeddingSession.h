#pragma once

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>

#include <memory>
#include <string>
#include <vector>

namespace cortexkernel::litertlm {

struct EmbeddingSessionConfig {
  std::string modelPath;
  int embeddingDimension = 0;
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator accelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator::CPU;
  bool allowFallback = true;
};

class LiteRtLmEmbeddingSession {
 public:
  explicit LiteRtLmEmbeddingSession(const EmbeddingSessionConfig& config);
  ~LiteRtLmEmbeddingSession();

  std::vector<float> runInference(const std::vector<float>& inputData);
  int outputSize() const;
  const EmbeddingSessionConfig& config() const { return config_; }

 private:
  struct Impl;
  EmbeddingSessionConfig config_;
  std::unique_ptr<Impl> impl_;
};

}  // namespace cortexkernel::litertlm
