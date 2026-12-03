#pragma once

#include <edgekernel/core/ai/ChatMessage.h>
#include <edgekernel/core/ai/InferenceResult.h>

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace edgekernel::litertlm {

struct ModalityStripResult {
  std::vector<::edgekernel::core::ai::ChatMessage> history;
  std::unordered_map<std::string, std::string> meta;
  std::optional<::edgekernel::core::ai::InferenceResult> error;
};

ModalityStripResult stripUnavailableModalities(
    std::vector<::edgekernel::core::ai::ChatMessage> history, bool vision_ok,
    bool audio_ok);

}  // namespace edgekernel::litertlm
