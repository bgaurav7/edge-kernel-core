#pragma once

#include <litekernel/core/ai/ChatMessage.h>
#include <litekernel/core/ai/ExecutionSettings.h>
#include <litekernel/core/ai/InferenceResult.h>

#include <vector>

#ifdef LITEKERNEL_WITH_LITERTLM
#include "runtime/conversation/conversation.h"
#include "runtime/conversation/io_types.h"
#endif

namespace litekernel::litertlm {

namespace ai = ::litekernel::core::ai;
#ifdef LITEKERNEL_WITH_LITERTLM

// Put History[0..prefaceCount-1] into Preface.messages so multi-turn Jinja
// templates see the full prior context. Pass 0 for a single-turn call (no
// prior turns to inject).
::litert::lm::Preface BuildLiteRtLmPreface(
    const std::vector<ai::ChatMessage>& History,
    const ai::ExecutionSettings& Settings, std::size_t prefaceCount = 0);

::litert::lm::Message ToLiteRtLmMessage(const ai::ChatMessage& Msg);

ai::InferenceResult MessageToInferenceResult(const ::litert::lm::Message& Json);

// Extract combined text from a LiteRT-LM "content" value:
// string → returns it directly; array → concatenates "text"-typed parts.
std::string extractTextContent(const ::litert::lm::Message& content);

#endif

}  // namespace litekernel::litertlm
