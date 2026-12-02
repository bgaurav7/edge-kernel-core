#pragma once

#ifdef LITEKERNEL_WITH_LITERTLM

#include <litekernel/core/ai/AiSettings.h>
#include <litekernel/core/ai/litertlm/LiteRtLm.h>

#include <cstdlib>
#include <memory>
#include <optional>
#include <string>

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmTextGeneration.h"
#include "testutil/RuntimeTestBootstrap.h"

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

namespace ai = ::litekernel::core::ai;
namespace litertlm = ::litekernel::litertlm;

inline std::string testModelId() { return detail::testModelId(); }

inline std::shared_ptr<litertlm::LiteRtLmChatCompletion> makeChatConnector(
    const std::string& modelId = "test-model",
    const std::string& modelPath = detail::liteRtModelPath(),
    const std::optional<ai::AiSettings>& settingsOverride = std::nullopt) {
  ensureRuntimeBootstrapped();
  (void)modelId;
  ai::AiSettings settings =
      settingsOverride ? *settingsOverride : ai::AiSettings{};
  if (!settingsOverride) {
    settings.model_path = modelPath;
    settings.accelerator = ai::AiAccelerator::CPU;
  }
  const std::string& path =
      settings.model_path.empty() ? modelPath : settings.model_path;
  auto conn = ai::litertlm::LiteRtLm::make_chat_completion(path, settings);
  return std::dynamic_pointer_cast<litertlm::LiteRtLmChatCompletion>(conn);
}

inline std::shared_ptr<litertlm::LiteRtLmTextGeneration> makeTextConnector(
    const std::string& modelId = "test-model",
    const std::string& modelPath = detail::liteRtModelPath(),
    const std::optional<ai::AiSettings>& settingsOverride = std::nullopt) {
  ensureRuntimeBootstrapped();
  (void)modelId;
  ai::AiSettings settings =
      settingsOverride ? *settingsOverride : ai::AiSettings{};
  if (!settingsOverride) {
    settings.model_path = modelPath;
    settings.accelerator = ai::AiAccelerator::CPU;
  }
  const std::string& path =
      settings.model_path.empty() ? modelPath : settings.model_path;
  auto conn = ai::litertlm::LiteRtLm::make_text_generation(path, settings);
  return std::dynamic_pointer_cast<litertlm::LiteRtLmTextGeneration>(conn);
}

}  // namespace TestUtil

#endif  // LITEKERNEL_WITH_LITERTLM
