#pragma once

#include <cortexkernel/core/ai/TextGenerationConnector.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLmTextGeneration.h>

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "LiteRtLmEngine.h"
#include "ai/runtime/cancellation/CancellationScope.h"
#include "ai/runtime/connector/ConnectorRuntimeSession.h"
#include "cortexkernel/core/runtime/InferenceSession.h"

namespace runtime = ::cortexkernel::ai::runtime;

#ifdef CK_WITH_LITERTLM
#include "LiteRtLmStreamingContext.h"
#include "runtime/engine/engine.h"
#endif

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
class LiteRtLmTextGeneration final
    : public ai::litertlm::LiteRtLmTextGeneration,
      public std::enable_shared_from_this<LiteRtLmTextGeneration> {
 public:
  struct Config {
    std::string modelId;
    EngineConfig engineConfig;
    std::shared_ptr<runtime::CancellationScope> agent_scope;
  };

  static std::shared_ptr<LiteRtLmTextGeneration> make_internal(
      std::shared_ptr<::cortexkernel::core::runtime::InferenceSession> session, 
      const ai::AiSettings& settings);

  ~LiteRtLmTextGeneration() override;

  std::string fetch_model_id() override;
  std::unordered_map<std::string, std::string> fetch_attributes() override;
  ai::InferenceResult run_generation(
      const std::string& prompt,
      const ai::ExecutionSettings& settings) override;
  void run_generation_streaming(
      const std::string& prompt, const ai::ExecutionSettings& settings,
      const std::shared_ptr<ai::StreamingCallback>& listener) override;
  ai::ModelInfo fetch_model_info() override;
  void cancel() override;

  runtime::ConnectorRuntimeSession* session_ctx() const { return session_ctx_.get(); }

  // True when a backend session was successfully attached at construction time.
  bool has_backend() const {
    if (!session_ctx_) return false;
    auto logical = session_ctx_->logical();
    return logical && logical->getBackendSession() != nullptr;
  }

 private:
  LiteRtLmTextGeneration(const Config& config,
                         std::shared_ptr<::cortexkernel::core::runtime::InferenceSession> session);

  static ai::InferenceResult errorResult(const std::string& message);

  Config config_;
  std::unique_ptr<runtime::ConnectorRuntimeSession> session_ctx_;
};

}  // namespace cortexkernel::litertlm
