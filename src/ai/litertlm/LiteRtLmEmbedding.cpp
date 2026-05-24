#include "LiteRtLmEmbedding.h"

#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/MetadataValues.h>

#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/connector/ConnectorRuntimeSession.h"

#include <cmath>
#include <iostream>

namespace runtime = ::cortexkernel::ai::runtime;

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
using ai::MetadataKeys;
using ai::MetadataValues;

LiteRtLmEmbedding::LiteRtLmEmbedding(const Config& config)
    : config_(config),
      session_ctx_(std::make_unique<runtime::ConnectorRuntimeSession>(config.modelId)),
      session_(
          std::make_shared<LiteRtLmEmbeddingSession>(config.sessionConfig)) {
}

LiteRtLmEmbedding::~LiteRtLmEmbedding() = default;

std::string LiteRtLmEmbedding::fetch_model_id() { return config_.modelId; }

std::unordered_map<std::string, std::string>
LiteRtLmEmbedding::fetch_attributes() {
  return {{MetadataKeys::EMBEDDING_DIMENSIONS,
           std::to_string(config_.sessionConfig.embeddingDimension)},
          {MetadataKeys::MAX_BATCH_SIZE, "1"},
          {MetadataKeys::SUPPORTS_VISION, MetadataValues::VALUE_FALSE}};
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

std::vector<float> LiteRtLmEmbedding::generate_embedding(
    const std::string& text) {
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

ai::ModelInfo LiteRtLmEmbedding::fetch_model_info() {
  ai::ModelInfo info;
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
