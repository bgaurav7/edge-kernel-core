#pragma once

#include "LiteRtLmEmbeddingSession.h"

#include <cortexkernel/ai/litertlm/LiteRtLmEmbedding.h>

namespace cortexkernel::litertlm {

class LiteRtLmEmbedding final : public cortexkernel::ai::litertlm::LiteRtLmEmbedding {
 public:
  struct Config {
    std::string modelId;
    EmbeddingSessionConfig sessionConfig;
    bool normalizeOutput = true;
  };

  explicit LiteRtLmEmbedding(const Config& config);
  ~LiteRtLmEmbedding() override = default;

  std::string fetch_model_id() override;
  std::unordered_map<std::string, std::string> fetch_attributes() override;
  std::vector<float> generate_embedding(const std::string& text) override;
  std::vector<std::vector<float>> generate_embeddings(
      const std::vector<std::string>& texts) override;
  cortexkernel::core::ModelInfo fetch_model_info() override;
  // Embeddings are synchronous; cancel() is a no-op.
  void cancel() override {}

 private:
  static std::vector<float> l2normalize(std::vector<float> values);
  std::vector<float> embedSingle(const std::string& text);

  Config config_;
  std::shared_ptr<LiteRtLmEmbeddingSession> session_;
};

}  // namespace cortexkernel::litertlm
