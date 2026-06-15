#pragma once

#include <cortexkernel/core/ai/EmbeddingGenerationConnector.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLmEmbedding.h>

#include "LiteRtLmEngineConfig.h"
#include "ai/runtime/cancellation/CancellationScope.h"
#include "ai/runtime/connector/ConnectorRuntimeSession.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"

namespace runtime = ::cortexkernel::ai::runtime;

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;

class LiteRtLmEmbedding final : public ai::litertlm::LiteRtLmEmbedding {
 public:
  struct Config {
    std::string modelId;
    EmbeddingSessionConfig sessionConfig;
    bool normalizeOutput = true;
    std::shared_ptr<runtime::CancellationScope> agent_scope;
  };

  static std::shared_ptr<LiteRtLmEmbedding> make_internal(
      const std::string& model_id, const ai::AiSettings& settings);

  // Deprecated: Use LiteRtLm::make_embedding() instead.
  // Direct construction bypasses factory backend validation.
  [[deprecated("Use LiteRtLm::make_embedding(). "
               "Direct construction bypasses backend validation.")]]
  explicit LiteRtLmEmbedding(const Config& config);

  [[deprecated("Use LiteRtLm::make_embedding(). "
               "Direct construction bypasses backend validation.")]]
  LiteRtLmEmbedding(const Config& config, const runtime::RuntimeRequest& request);
  ~LiteRtLmEmbedding() override;

  std::string fetch_model_id() override;
  std::unordered_map<std::string, std::string> fetch_attributes() override;

  // Returns an empty vector when no embedding-capable backend is registered.
  // Callers must check for empty before using the result.
  std::vector<float> generate_embedding(const std::string& text) override;
  std::vector<std::vector<float>> generate_embeddings(
      const std::vector<std::string>& texts) override;
  ai::ModelInfo fetch_model_info() override;
  void cancel() override {}

  // True when a backend session was successfully attached at construction time.
  bool is_backend_available() const { return backend_available_; }

 private:
  static std::vector<float> l2normalize(std::vector<float> values);
  std::vector<float> embedSingle(const std::string& text);

  Config config_;
  std::unique_ptr<runtime::ConnectorRuntimeSession> session_ctx_;
  bool backend_available_ = false;
};

}  // namespace cortexkernel::litertlm
