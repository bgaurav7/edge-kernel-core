#pragma once

#ifdef CK_WITH_LITERTLM

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <string>

namespace cortexkernel::litertlm {

using LiteRtLmModelFamily =
    com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmModelFamily;

// Detects the model family from the model file path by matching basename
// patterns (case-insensitive). Called automatically when EngineConfig.modelFamily
// == AUTO. Result is not cached — callers that call this on every inference
// should cache externally.
LiteRtLmModelFamily detectModelFamily(const std::string& modelPath);

// Returns true when this family supports chain-of-thought thinking mode.
bool familySupportsThinking(LiteRtLmModelFamily family);

// Fills startToken / endToken with the thinking delimiters for the given family.
// Both are set to empty strings for families that do not support thinking.
void thinkingTokens(LiteRtLmModelFamily family,
                    std::string& startToken,
                    std::string& endToken);

// Returns true when the model's Jinja template is gated on an `enable_thinking`
// variable in the Preface extra_context (Qwen3 style).
// When true, callers must inject extra_context["enable_thinking"]="true" into
// the Preface before creating the Conversation.
bool familyUsesThinkingTemplateVar(LiteRtLmModelFamily family);

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
