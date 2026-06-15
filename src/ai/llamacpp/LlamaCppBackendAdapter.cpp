#include "LlamaCppBackendAdapter.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"

namespace cortexkernel::ai::llamacpp {

class LlamaCppSession : public runtime::IBackendSession {
 public:
  runtime::RuntimeResponse execute(const runtime::RuntimeRequest& request) override {
    runtime::RuntimeResponse res;
    res.sessionId = request.sessionId;
    res.result.finish_reason = cortexkernel::core::ai::FinishReason::STOP;
    return res;
  }

  std::shared_ptr<runtime::IInferenceJob> executeStreaming(
      const runtime::RuntimeRequest& /*request*/) override {
    return nullptr;
  }

  void reset() override {}
  void cancel() override {}
  absl::StatusOr<std::vector<float>> executeEmbedding(const runtime::RuntimeRequest& /*request*/) override {
    return std::vector<float>{0.1f, 0.2f, 0.3f};
  }
};

LlamaCppBackendAdapter::LlamaCppBackendAdapter() {
  caps_.supported_extensions = {".gguf"};
  caps_.supports_embeddings = true;
  caps_.supports_streaming = true;
  caps_.supports_kv_reuse = false;
  caps_.supports_vision = false;
  caps_.supports_audio = false;
  caps_.supports_tools = false;
}

std::shared_ptr<runtime::IBackendModel> LlamaCppBackendAdapter::loadModel(
    const std::string& modelPath, const runtime::RuntimeRequest& /*request*/) {
  return std::make_shared<LlamaCppBackendModel>(modelPath);
}

std::shared_ptr<runtime::IBackendSession> LlamaCppBackendAdapter::createSession(
    std::shared_ptr<runtime::IBackendModel> /*model*/) {
  return std::make_shared<LlamaCppSession>();
}

}  // namespace cortexkernel::ai::llamacpp
