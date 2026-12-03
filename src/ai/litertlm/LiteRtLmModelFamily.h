#pragma once

#ifdef EDGEKERNEL_WITH_LITERTLM

#include <edgekernel/core/ai/AiSettings.h>

#include <string>

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;
using ai::AiModelFamily;

// Detects the model family from the model file path by matching basename
// patterns (case-insensitive). Called automatically when
// EngineConfig.modelFamily
// == AUTO. Result is not cached — callers that call this on every inference
// should cache externally.
AiModelFamily detectModelFamily(const std::string& modelPath);

// Returns true when this family supports chain-of-thought thinking mode.
bool familySupportsThinking(AiModelFamily family);

// Fills startToken / endToken with the thinking delimiters for the given
// family. Both are set to empty strings for families that do not support
// thinking.
void thinkingTokens(AiModelFamily family, std::string& startToken,
                    std::string& endToken);

// Returns true when the model's Jinja template is gated on an `enable_thinking`
// variable in the Preface extra_context (Qwen3 style).
// When true, callers must inject extra_context["enable_thinking"]="true" into
// the Preface before creating the Conversation.
bool familyUsesThinkingTemplateVar(AiModelFamily family);

}  // namespace edgekernel::litertlm

#endif  // EDGEKERNEL_WITH_LITERTLM
