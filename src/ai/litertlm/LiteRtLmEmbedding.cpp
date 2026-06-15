#include <iostream>
#include "LiteRtLmEmbedding.h"

#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/MetadataValues.h>

#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/sessions/SessionCoordinator.h"
#include "ai/runtime/connector/ConnectorRuntimeSession.h"
#include "ai/runtime/orchestration/ModelOrchestrator.h"
#include "absl/log/check.h"
#include "absl/log/log.h"

namespace runtime = ::cortexkernel::ai::runtime;

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
using ai::MetadataKeys;
using ai::MetadataValues;

LiteRtLmEmbedding::LiteRtLmEmbedding(const Config& config, const runtime::RuntimeRequest& request)
    : config_(config),
      session_ctx_(std::make_unique<runtime::ConnectorRuntimeSession>(
          config.modelId, config.agent_scope)) {
#ifdef CK_WITH_LITERTLM
  auto session_res = runtime::RuntimeHost::instance().orchestrator().createSession(
      config_.sessionConfig.modelPath, request);

  if (session_res.ok()) {
    if (auto logical = session_ctx_->logical()) {
      logical->attachBackendSession(session_res.value());
      backend_available_ = true;
    }
  } else {
    // Routing failed — most likely cause: no registered backend declares
    // supports_embeddings=true.  LiteRtLmBackendAdapter intentionally sets
    // supports_embeddings=false because LiteRT-LM does not expose a dedicated
    // embedding API.  generate_embedding() will return empty vectors until a
    // capable backend is registered.
    LOG(ERROR) << "[LiteRtLmEmbedding] No embedding-capable backend available for '"
               << config_.sessionConfig.modelPath
               << "'. Routing error: " << session_res.status().message()
               << ". Register a backend with supports_embeddings=true before creating "
                  "embedding connectors.";
  }
#endif
}

LiteRtLmEmbedding::LiteRtLmEmbedding(const Config& config)
    : config_(config),
      session_ctx_(std::make_unique<runtime::ConnectorRuntimeSession>(
          config.modelId, config.agent_scope)) {
#ifdef CK_WITH_LITERTLM
  runtime::RuntimeRequest req;
  req.metadata["task_type"] = "embedding";
  auto session_res = runtime::RuntimeHost::instance().orchestrator().createSession(
      config_.sessionConfig.modelPath, req);

  if (session_res.ok()) {
    if (auto logical = session_ctx_->logical()) {
      logical->attachBackendSession(session_res.value());
      backend_available_ = true;
    }
  } else {
    LOG(ERROR) << "[LiteRtLmEmbedding] No embedding-capable backend available for '"
               << config_.sessionConfig.modelPath
               << "'. Routing error: " << session_res.status().message()
               << ". Register a backend with supports_embeddings=true before creating "
                  "embedding connectors.";
  }
#endif
}

LiteRtLmEmbedding::~LiteRtLmEmbedding() = default;

std::string LiteRtLmEmbedding::fetch_model_id() { return config_.modelId; }

std::unordered_map<std::string, std::string>
LiteRtLmEmbedding::fetch_attributes() {
  return {{MetadataKeys::EMBEDDING_DIMENSIONS,
           "1536"}, // Stubbed
          {MetadataKeys::MAX_BATCH_SIZE, "1"},
          {MetadataKeys::SUPPORTS_VISION, MetadataValues::VALUE_FALSE}};
}

std::vector<float> LiteRtLmEmbedding::generate_embedding(const std::string& text) {
  return embedSingle(text);
}

std::vector<std::vector<float>> LiteRtLmEmbedding::generate_embeddings(
    const std::vector<std::string>& texts) {
  std::vector<std::vector<float>> results;
  results.reserve(texts.size());
  for (const auto& text : texts) {
    results.push_back(embedSingle(text));
  }
  return results;
}

ai::ModelInfo LiteRtLmEmbedding::fetch_model_info() {
  ai::ModelInfo info;
  info.model_id = config_.modelId;
  info.display_name = "LiteRT-LM Embedding Model";
  info.attributes = fetch_attributes();
  return info;
}

std::vector<float> LiteRtLmEmbedding::l2normalize(std::vector<float> values) {
  float sum_sq = 0.0f;
  for (float v : values) {
    sum_sq += v * v;
  }
  float norm = std::sqrt(sum_sq);
  if (norm > 1e-6f) {
    for (float& v : values) {
      v /= norm;
    }
  }
  return values;
}

std::vector<float> LiteRtLmEmbedding::embedSingle(const std::string& text) {
  if (!backend_available_) {
    // In debug builds, crash immediately so the developer sees the root cause.
    // Reaching here means the instance was created via direct construction (not
    // the factory), which bypassed the backend-validation check that returns
    // nullptr. Use LiteRtLm::make_embedding() to prevent this.
    DCHECK(backend_available_)
        << "[LiteRtLmEmbedding] generate_embedding() called on a broken "
           "instance (no backend session). "
           "Use LiteRtLm::make_embedding() — its factory returns nullptr when "
           "no embedding-capable backend is registered.";
    LOG(ERROR) << "[LiteRtLmEmbedding] generate_embedding() called but no "
                  "backend is available. See construction-time error for the "
                  "root cause. Use LiteRtLm::make_embedding().";
    return {};
  }

  auto logical = session_ctx_->logical();
  if (!logical) return {};

  auto backend = logical->getBackendSession();
  if (!backend) return {};

  runtime::RuntimeRequest req;
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  req.history = {msg};
  req.sessionId = logical->id();
  req.metadata["task_type"] = "embedding";

  auto res = backend->executeEmbedding(req);
  if (!res.ok()) {
    LOG(ERROR) << "[LiteRtLmEmbedding] Embedding generation failed: "
               << res.status().message();
    return {};
  }
  return res.value();
}

}  // namespace cortexkernel::litertlm
