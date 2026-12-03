#include "LiteRtLmEmbedding.h"

#include <edgekernel/core/ai/MetadataKeys.h>
#include <edgekernel/core/ai/MetadataValues.h>
#include <edgekernel/core/runtime/InferenceSession.h>

#include <cmath>
#include <iostream>

#include "ai/runtime/connector/ConnectorRuntimeSession.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"

namespace runtime = ::edgekernel::ai::runtime;

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;
using ai::MetadataKeys;
using ai::MetadataValues;

LiteRtLmEmbedding::LiteRtLmEmbedding(
    const Config& config,
    const std::shared_ptr<::edgekernel::core::runtime::InferenceSession>&
        session)
    : config_(config),
      session_ctx_(std::make_unique<runtime::ConnectorRuntimeSession>(
          session->get_id(), false /* owns_session */)) {
  auto logical = session_ctx_->logical();
  if (logical && logical->getBackendSession() != nullptr) {
    backend_available_ = true;
  }
}

LiteRtLmEmbedding::~LiteRtLmEmbedding() = default;

std::string LiteRtLmEmbedding::fetch_model_id() { return config_.modelId; }

std::unordered_map<std::string, std::string>
LiteRtLmEmbedding::fetch_attributes() {
  return {{MetadataKeys::EMBEDDING_DIMENSIONS, "1536"},  // Stubbed
          {MetadataKeys::MAX_BATCH_SIZE, "1"},
          {MetadataKeys::SUPPORTS_VISION, MetadataValues::VALUE_FALSE}};
}

std::vector<float> LiteRtLmEmbedding::generate_embedding(
    const std::string& text) {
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
  req.qos = logical->executionPriority();

  runtime::EmbeddingResult result =
      runtime::EmbeddingResult::failure("not executed");

  // Route through the scheduler for uniform admission control — same governance
  // contract as sync chat/text-gen paths.
  struct EmbeddingJob final : public runtime::IInferenceJob {
    std::shared_ptr<runtime::IBackendSession> session;
    runtime::RuntimeRequest request;
    runtime::EmbeddingResult* out;

    void execute() override {
      *out = session->executeEmbedding(request);
      setState(runtime::RequestState::COMPLETED);
    }
    void cancel() override { setState(runtime::RequestState::CANCELLED); }
  };

  auto job = std::make_shared<EmbeddingJob>();
  job->session = std::move(backend);
  job->request = std::move(req);
  job->out = &result;
  job->setQoS(job->request.qos);
  job->setCancellation(
      runtime::CancellationScope::create("inference", logical->cancellation()));

  if (!runtime::RuntimeHost::instance().scheduler().executeSync(job)) {
    std::cerr << "[LiteRtLmEmbedding] Request rejected by governor\n";
    return {};
  }

  if (!result.ok() || !result.value) {
    std::cerr << "Embedding generation failed: " << result.error << "\n";
    return {};
  }
  return std::move(*result.value);
}

}  // namespace edgekernel::litertlm
