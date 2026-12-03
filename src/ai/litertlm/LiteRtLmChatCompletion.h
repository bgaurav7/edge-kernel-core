#pragma once

#include <edgekernel/core/ai/ChatCompletionConnector.h>
#include <edgekernel/core/ai/litertlm/LiteRtLmChatCompletion.h>

#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include "LiteRtLmEngine.h"
#include "ai/runtime/cancellation/CancellationScope.h"
#include "ai/runtime/connector/ConnectorRuntimeSession.h"
#include "edgekernel/core/runtime/InferenceSession.h"

namespace runtime = ::edgekernel::ai::runtime;

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;

class LiteRtLmChatCompletion final
    : public ai::litertlm::LiteRtLmChatCompletion {
 public:
  struct Config {
    std::string modelId;
    EngineConfig engineConfig;
    std::shared_ptr<runtime::CancellationScope> agent_scope;
  };

  static std::shared_ptr<LiteRtLmChatCompletion> make_internal(
      const std::shared_ptr<::edgekernel::core::runtime::InferenceSession>&
          session,
      const ai::AiSettings& settings);

  ~LiteRtLmChatCompletion() override;

  std::string fetch_model_id() override;
  std::unordered_map<std::string, std::string> fetch_attributes() override;
  ai::InferenceResult run_completion(
      const std::vector<ai::ChatMessage>& history,
      const ai::ExecutionSettings& settings) override;
  void run_completion_streaming(
      const std::vector<ai::ChatMessage>& history,
      const ai::ExecutionSettings& settings,
      const std::shared_ptr<ai::StreamingCallback>& listener) override;
  ai::InferenceResult submit_tool_result(
      const ai::ToolResult& result,
      const ai::ExecutionSettings& settings) override;
  ai::ModelInfo fetch_model_info() override;
  void cancel() override;

  runtime::ConnectorRuntimeSession* session_ctx() const {
    return session_ctx_.get();
  }

  // True when the orchestrator successfully attached a backend session at
  // construction time.
  bool has_backend() const {
    if (!session_ctx_) return false;
    auto logical = session_ctx_->logical();
    return logical && logical->getBackendSession() != nullptr;
  }

 private:
  LiteRtLmChatCompletion(
      const Config& config,
      const std::shared_ptr<::edgekernel::core::runtime::InferenceSession>&
          session);

  static ai::InferenceResult errorResult(const std::string& message);

  Config config_;
  std::unique_ptr<runtime::ConnectorRuntimeSession> session_ctx_;
};

}  // namespace edgekernel::litertlm
