#pragma once

#include "LiteRtEmbeddingSession.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtEmbedding.h>

namespace cortexkernel::litertlm {

class LiteRtEmbedding final : public com::cortexswarm::cortexkernel::ai::litertlm::LiteRtEmbedding {
 public:
  struct Config {
    std::string modelId;
    EmbeddingSessionConfig sessionConfig;
    bool normalizeOutput = true;
  };

  explicit LiteRtEmbedding(const Config& config);
  ~LiteRtEmbedding() override = default;

  std::string fetch_model_id() override;
  std::unordered_map<std::string, std::string> fetch_attributes() override;
  std::vector<float> generate_embedding(const std::string& text) override;
  std::vector<std::vector<float>> generate_embeddings(
      const std::vector<std::string>& texts) override;
  com::cortexswarm::cortexkernel::core::ModelInfo fetch_model_info() override;

 private:
  static std::vector<float> l2normalize(std::vector<float> values);
  std::vector<float> embedSingle(const std::string& text);

  Config config_;
  std::shared_ptr<LiteRtEmbeddingSession> session_;
};

}  // namespace cortexkernel::litertlm
