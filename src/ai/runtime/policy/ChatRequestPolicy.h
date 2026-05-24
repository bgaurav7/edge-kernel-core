#pragma once

#include <string>
#include <vector>
#include <optional>
#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ErrorMessages.h>
#include <cortexkernel/core/ai/InferenceResult.h>
#include <cortexkernel/core/ai/MetadataKeys.h>

namespace cortexkernel::ai::runtime {

namespace ai_core = ::cortexkernel::core::ai;

/**
 * ChatRequestPolicy: Shared validation logic for chat completion requests.
 * Extracted from LiteRtLm to ensure consistent backend-agnostic validation.
 */
class ChatRequestPolicy {
 public:
  static std::optional<ai_core::InferenceResult> validateRequest(
      const std::vector<ai_core::ChatMessage>& history) {
    
    if (history.empty()) {
      return errorResult("history must not be empty");
    }
    if (history.back().role == ai_core::ChatRole::SYSTEM) {
      return errorResult("last message must not be SYSTEM role");
    }
    
    return std::nullopt;
  }

 private:
  static ai_core::InferenceResult errorResult(const std::string& message) {
    ai_core::InferenceResult result;
    result.finish_reason = ai_core::FinishReason::OTHER;
    result.metadata[ai_core::MetadataKeys::ERROR] = message;
    return result;
  }
};

}  // namespace cortexkernel::ai::runtime
