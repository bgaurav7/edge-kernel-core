#pragma once

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmTextGeneration.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmAccelerator.h>

#include <cstdlib>
#include <memory>
#include <string>

namespace TestUtil {

namespace detail {
inline std::string liteRtModelPath() {
  const char* p = std::getenv("LITERT_MODEL_PATH");
  return p ? std::string(p) : std::string{};
}
inline std::string llamaModelPath() {
  const char* p = std::getenv("LLAMA_MODEL_PATH");
  return p ? std::string(p) : std::string{};
}
}  // namespace detail

inline std::shared_ptr<cortexkernel::litertlm::LiteRtLmChatCompletion> makeChatConnector(
    const std::string& modelId = "test-model",
    const std::string& modelPath = detail::liteRtModelPath()) {
  cortexkernel::litertlm::LiteRtLmChatCompletion::Config cfg;
  cfg.modelId = modelId;
  cfg.engineConfig.modelPath = modelPath;
  cfg.engineConfig.accelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator::CPU;
  return std::make_shared<cortexkernel::litertlm::LiteRtLmChatCompletion>(cfg);
}

inline std::shared_ptr<cortexkernel::litertlm::LiteRtLmTextGeneration> makeTextConnector(
    const std::string& modelId = "test-model",
    const std::string& modelPath = detail::liteRtModelPath()) {
  cortexkernel::litertlm::LiteRtLmTextGeneration::Config cfg;
  cfg.modelId = modelId;
  cfg.engineConfig.modelPath = modelPath;
  cfg.engineConfig.accelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator::CPU;
  return std::make_shared<cortexkernel::litertlm::LiteRtLmTextGeneration>(cfg);
}

}  // namespace TestUtil

#endif  // CK_WITH_LITERTLM
