#pragma once

#include <litekernel/core/ai/ChatMessage.h>
#include <litekernel/core/ai/InferenceResult.h>

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace litekernel::litertlm {

struct ModalityStripResult {
  std::vector<::litekernel::core::ai::ChatMessage> history;
  std::unordered_map<std::string, std::string> meta;
  std::optional<::litekernel::core::ai::InferenceResult> error;
};

ModalityStripResult stripUnavailableModalities(
    std::vector<::litekernel::core::ai::ChatMessage> history, bool vision_ok,
    bool audio_ok);

}  // namespace litekernel::litertlm
