#pragma once

#include <cortexkernel/core/ai/EmbeddingGenerationConnector.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLmEmbedding.h>

#include "LiteRtLmEmbeddingSession.h"
#include "ai/runtime/connector/ConnectorRuntimeSession.h"

namespace runtime = ::cortexkernel::ai::runtime;

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
class LiteRtLmEmbedding final : public ai::litertlm::LiteRtLmEmbedding {
 public:
  struct Config {
    std::string modelId;
    EmbeddingSessionConfig sessionConfig;
    bool normalizeOutput = true;
  };

  static std::shared_ptr<LiteRtLmEmbedding> make_internal(
      const std::string& model_id, const ai::AiSettings& settings);

  explicit LiteRtLmEmbedding(const Config& config);
  ~LiteRtLmEmbedding() override;

  std::string fetch_model_id() override;
  std::unordered_map<std::string, std::string> fetch_attributes() override;
  std::vector<float> generate_embedding(const std::string& text) override;
  std::vector<std::vector<float>> generate_embeddings(
      const std::vector<std::string>& texts) override;
  ai::ModelInfo fetch_model_info() override;
  void cancel() override {}

 private:
  static std::vector<float> l2normalize(std::vector<float> values);
  std::vector<float> embedSingle(const std::string& text);

  Config config_;
  // RAII session management (Phase 3 extraction).
  std::unique_ptr<runtime::ConnectorRuntimeSession> session_ctx_;

  std::shared_ptr<LiteRtLmEmbeddingSession> session_;
};

}  // namespace cortexkernel::litertlm
