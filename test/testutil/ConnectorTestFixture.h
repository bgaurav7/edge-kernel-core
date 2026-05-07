#pragma once

#ifdef CK_WITH_LITERTLM

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmAccelerator.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmChatCompletion.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmTextGeneration.h>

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
inline std::string testModelId() {
  const char* p = std::getenv("LITERT_MODEL_ID");
  return (p && p[0]) ? std::string(p) : std::string{"test-model"};
}
}  // namespace detail

namespace ck_ai = com::cortexswarm::cortexkernel::ai::litertlm;

inline std::string testModelId() { return detail::testModelId(); }

inline std::shared_ptr<ck_ai::LiteRtLmChatCompletion> makeChatConnector(
    const std::string& modelId = "test-model",
    const std::string& modelPath = detail::liteRtModelPath()) {
  ck_ai::LiteRtLmSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = ck_ai::LiteRtLmAccelerator::CPU;
  return ck_ai::LiteRtLmChatCompletion::make(modelId, settings);
}

inline std::shared_ptr<ck_ai::LiteRtLmTextGeneration> makeTextConnector(
    const std::string& modelId = "test-model",
    const std::string& modelPath = detail::liteRtModelPath()) {
  ck_ai::LiteRtLmSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = ck_ai::LiteRtLmAccelerator::CPU;
  return ck_ai::LiteRtLmTextGeneration::make(modelId, settings);
}

}  // namespace TestUtil

#endif  // CK_WITH_LITERTLM
