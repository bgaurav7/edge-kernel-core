#pragma once

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtSettings.h>

#include <memory>
#include <string>
#include <vector>

namespace cortexkernel::litertlm {

struct EmbeddingSessionConfig {
  std::string modelPath;
  int embeddingDimension = 0;
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator accelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator::CPU;
  bool allowFallback = true;
};

class LiteRtEmbeddingSession {
 public:
  explicit LiteRtEmbeddingSession(const EmbeddingSessionConfig& config);
  ~LiteRtEmbeddingSession();

  std::vector<float> runInference(const std::vector<float>& inputData);
  int outputSize() const;
  const EmbeddingSessionConfig& config() const { return config_; }

 private:
  struct Impl;
  EmbeddingSessionConfig config_;
  std::unique_ptr<Impl> impl_;
};

}  // namespace cortexkernel::litertlm
