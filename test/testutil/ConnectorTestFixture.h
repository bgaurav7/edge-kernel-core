#pragma once

#ifdef CK_WITH_LITERTLM

#include <cortexkernel/core/ai/AiSettings.h>

#include <cstdlib>
#include <memory>
#include <string>

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmTextGeneration.h"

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
inline std::string testModelId() {
  const char* p = std::getenv("LITERT_MODEL_ID");
  return (p && p[0]) ? std::string(p) : std::string{"test-model"};
}
}  // namespace detail

namespace ai = ::cortexkernel::core::ai;
namespace litertlm = ::cortexkernel::litertlm;

inline std::string testModelId() { return detail::testModelId(); }

inline std::shared_ptr<litertlm::LiteRtLmChatCompletion> makeChatConnector(
    const std::string& modelId = "test-model",
    const std::string& modelPath = detail::liteRtModelPath()) {
  ai::AiSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = ai::AiAccelerator::CPU;
  return litertlm::LiteRtLmChatCompletion::make_internal(modelId, settings);
}

inline std::shared_ptr<litertlm::LiteRtLmTextGeneration> makeTextConnector(
    const std::string& modelId = "test-model",
    const std::string& modelPath = detail::liteRtModelPath()) {
  ai::AiSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = ai::AiAccelerator::CPU;
  return litertlm::LiteRtLmTextGeneration::make_internal(modelId, settings);
}

}  // namespace TestUtil

#endif  // CK_WITH_LITERTLM
