#include "LiteRtLmEmbedding.h"

#include <cmath>
#include <iostream>

namespace cortexkernel::litertlm {

LiteRtLmEmbedding::LiteRtLmEmbedding(const Config& config)
    : config_(config), session_(std::make_shared<LiteRtLmEmbeddingSession>(config.sessionConfig)) {}

std::string LiteRtLmEmbedding::fetch_model_id() { return config_.modelId; }

std::unordered_map<std::string, std::string> LiteRtLmEmbedding::fetch_attributes() {
  return {{"embedding_dimensions", std::to_string(config_.sessionConfig.embeddingDimension)},
          {"max_batch_size", "1"},
          {"supports_vision", "false"}};
}

std::vector<float> LiteRtLmEmbedding::embedSingle(const std::string& text) {
  std::vector<float> input;
  input.reserve(text.size());
  // TODO: Replace with the model's actual tokenizer before production.
  // Current implementation passes raw UTF-8 bytes as float values.
  for (unsigned char ch : text) {
    input.push_back(static_cast<float>(ch));
  }

  auto output = session_->runInference(input);
  if (config_.normalizeOutput) {
    return l2normalize(std::move(output));
  }
  return output;
}

std::vector<float> LiteRtLmEmbedding::generate_embedding(const std::string& text) {
  try {
    return embedSingle(text);
  } catch (const std::exception& e) {
    std::cerr << "[LiteRtLm] generate_embedding failed: " << e.what() << "\n";
    return {};
  }
}

std::vector<std::vector<float>> LiteRtLmEmbedding::generate_embeddings(
    const std::vector<std::string>& texts) {
  try {
    std::vector<std::vector<float>> result;
    result.reserve(texts.size());
    // TODO: Implement true batched inference when maxBatchSize > 1
    for (const auto& text : texts) {
      result.push_back(embedSingle(text));
    }
    return result;
  } catch (const std::exception& e) {
    std::cerr << "[LiteRtLm] generate_embeddings failed: " << e.what() << "\n";
    return {};
  }
}

com::cortexswarm::cortexkernel::core::ModelInfo LiteRtLmEmbedding::fetch_model_info() {
  com::cortexswarm::cortexkernel::core::ModelInfo info;
  info.model_id = config_.modelId;
  info.attributes = fetch_attributes();
  return info;
}

std::vector<float> LiteRtLmEmbedding::l2normalize(std::vector<float> values) {
  float norm = 0.0f;
  for (float value : values) {
    norm += value * value;
  }
  norm = std::sqrt(norm);
  if (norm > 1e-9f) {
    for (float& value : values) {
      value /= norm;
    }
  }
  return values;
}

}  // namespace cortexkernel::litertlm
