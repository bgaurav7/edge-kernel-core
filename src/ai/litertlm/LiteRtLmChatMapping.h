#pragma once

#include <edgekernel/core/ai/ChatMessage.h>
#include <edgekernel/core/ai/ExecutionSettings.h>
#include <edgekernel/core/ai/InferenceResult.h>

#include <string>
#include <vector>

#ifdef EDGEKERNEL_WITH_LITERTLM
#include "runtime/conversation/conversation.h"
#include "runtime/conversation/io_types.h"
#endif

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;
#ifdef EDGEKERNEL_WITH_LITERTLM

// Put History[0..prefaceCount-1] into Preface.messages so multi-turn Jinja
// templates see the full prior context. Pass 0 for a single-turn call (no
// prior turns to inject).
::litert::lm::Preface BuildLiteRtLmPreface(
    const std::vector<ai::ChatMessage>& History,
    const ai::ExecutionSettings& Settings, std::size_t prefaceCount = 0);

::litert::lm::Message ToLiteRtLmMessage(const ai::ChatMessage& Msg);

std::vector<ai::ToolCall> extractToolCallsFromWireMessage(
    const ::litert::lm::Message& Msg);

ai::InferenceResult MessageToInferenceResult(const ::litert::lm::Message& Json);

// Parse wire JSON in the LiteRT-LM library TU (avoids nlohmann ABI skew in
// tests).
ai::InferenceResult MessageToInferenceResultFromJson(const std::string& json);

// Extract combined text from a LiteRT-LM "content" value:
// string → returns it directly; array → concatenates "text"-typed parts.
std::string extractTextContent(const ::litert::lm::Message& content);

#endif

}  // namespace edgekernel::litertlm
