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

::litert::lm::Preface BuildLiteRtPreface(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& History,
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& Settings);

::litert::lm::Message ToLiteRtMessage(
    const com::cortexswarm::cortexkernel::core::ChatMessage& Msg);

com::cortexswarm::cortexkernel::core::InferenceResult MessageToInferenceResult(
    const ::litert::lm::Message& Json);

#endif

}  // namespace cortexkernel::litertlm
