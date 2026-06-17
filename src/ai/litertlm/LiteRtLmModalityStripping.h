#pragma once

#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/InferenceResult.h>

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace cortexkernel::litertlm {

struct ModalityStripResult {
  std::vector<::cortexkernel::core::ai::ChatMessage> history;
  std::unordered_map<std::string, std::string> meta;
  std::optional<::cortexkernel::core::ai::InferenceResult> error;
};

ModalityStripResult stripUnavailableModalities(
    std::vector<::cortexkernel::core::ai::ChatMessage> history, bool vision_ok,
    bool audio_ok);

}  // namespace cortexkernel::litertlm
