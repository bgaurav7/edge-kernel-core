#pragma once

#include <vector>

#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>
#include <com/cortexswarm/cortexkernel/core/InferenceResult.h>

#ifdef CK_WITH_LITERTLM
#include "runtime/conversation/conversation.h"
#include "runtime/conversation/io_types.h"
#endif

namespace cortexkernel::litertlm {

#ifdef CK_WITH_LITERTLM

// Put History[0..prefaceCount-1] into Preface.messages so multi-turn Jinja
// templates see the full prior context. Pass 0 for a single-turn call (no
// prior turns to inject).
::litert::lm::Preface BuildLiteRtLmPreface(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& History,
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& Settings,
    std::size_t prefaceCount = 0);

::litert::lm::Message ToLiteRtLmMessage(
    const com::cortexswarm::cortexkernel::core::ChatMessage& Msg);

com::cortexswarm::cortexkernel::core::InferenceResult MessageToInferenceResult(
    const ::litert::lm::Message& Json);

// Extract combined text from a LiteRT-LM "content" value:
// string → returns it directly; array → concatenates "text"-typed parts.
std::string extractTextContent(const ::litert::lm::Message& content);

#endif

}  // namespace cortexkernel::litertlm
