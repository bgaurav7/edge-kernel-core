#pragma once

#include <cortexkernel/core/ai/AiSettings.h>

#include <memory>
#include <string>
#include <vector>

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
struct EmbeddingSessionConfig {
  std::string modelPath;
  int embeddingDimension = 0;
  ai::AiAccelerator accelerator = ai::AiAccelerator::CPU;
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
