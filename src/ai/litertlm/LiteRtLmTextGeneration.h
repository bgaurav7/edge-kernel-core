#pragma once

#include "LiteRtLmEngine.h"

#include <cortexkernel/ai/litertlm/LiteRtLmTextGeneration.h>

#ifdef CK_WITH_LITERTLM
#include "LiteRtLmStreamingContext.h"
#include "runtime/conversation/conversation.h" // Add this!
#include <memory>
#include <mutex>
#endif

namespace litert::lm {
class Conversation;
}

namespace cortexkernel::litertlm {

class LiteRtLmTextGeneration final
    : public cortexkernel::ai::litertlm::LiteRtLmTextGeneration,
      public std::enable_shared_from_this<LiteRtLmTextGeneration> {
 public:
  struct Config {
    std::string modelId;
    EngineConfig engineConfig;
  };

  explicit LiteRtLmTextGeneration(const Config& config);
  ~LiteRtLmTextGeneration() override = default;

  std::string fetch_model_id() override;
  std::unordered_map<std::string, std::string> fetch_attributes() override;
  cortexkernel::core::InferenceResult run_generation(
      const std::string& prompt,
      const cortexkernel::core::ExecutionSettings& settings) override;
  void run_generation_streaming(
      const std::string& prompt,
      const cortexkernel::core::ExecutionSettings& settings,
      const std::shared_ptr<cortexkernel::core::StreamingListener>& listener)
      override;
  cortexkernel::core::ModelInfo fetch_model_info() override;

  // Best-effort cancel of the in-flight streaming call, if any.
  void cancel() override;

 private:
  static cortexkernel::core::InferenceResult errorResult(
      const std::string& message);
  Config config_;
#ifdef CK_WITH_LITERTLM
  std::shared_ptr<LiteRtLmEngine> engine_;
  std::weak_ptr<LiteRtLmStreamingContext> active_context_;
  std::shared_ptr<::litert::lm::Conversation> active_conv_; // Add this!
  std::mutex active_context_mutex_;
#endif
};

}  // namespace cortexkernel::litertlm
