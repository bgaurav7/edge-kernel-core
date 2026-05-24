#pragma once

#include <cortexkernel/core/ai/TextGenerationConnector.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLmTextGeneration.h>

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "LiteRtLmEngine.h"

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
  };

  static std::shared_ptr<LiteRtLmTextGeneration> make_internal(
      const std::string& model_id, const ai::AiSettings& settings);

  explicit LiteRtLmTextGeneration(const Config& config);
#ifdef CK_WITH_LITERTLM
  LiteRtLmTextGeneration(const Config& config,
                         std::shared_ptr<LiteRtLmEngine> engine);
#endif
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

 private:
  static ai::InferenceResult errorResult(const std::string& message);

  Config config_;
  // Logical session id from ai::runtime::SessionCoordinator (Phase 2).
  std::string session_id_;

#ifdef CK_WITH_LITERTLM
  std::weak_ptr<LiteRtLmStreamingContext> active_context_;
  std::shared_ptr<::litert::lm::Engine::Session> active_session_;
  std::mutex active_context_mutex_;
#endif
};

}  // namespace cortexkernel::litertlm
