#pragma once

#include <exception>

#include <litekernel/core/ai/FinishReason.h>
#include <litekernel/core/ai/MetadataKeys.h>

#include "ai/runtime/cancellation/CancellationScope.h"
#include "ai/runtime/interfaces/BackendInterfaces.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"

namespace litekernel::ai::runtime {

/**
 * SyncInferenceJob: Shared synchronous job wrapper for connectors.
 *
 * Eliminates the duplicated anonymous struct pattern in LiteRtLmChatCompletion
 * and LiteRtLmTextGeneration. Routes through the scheduler for unified admission
 * control and governance — same path as async streaming.
 */
struct SyncInferenceJob final : public IInferenceJob {
  std::shared_ptr<IBackendSession> session;
  RuntimeRequest request;
  RuntimeResponse response;

  void execute() override {
    request.cancellation = cancellation();
    try {
      response = session->execute(request);
      setState(RequestState::COMPLETED);
    } catch (const std::exception& e) {
      // Never let a backend exception reach the generated bindings.
      response.sessionId = request.sessionId;
      response.result.finish_reason = ::litekernel::core::ai::FinishReason::OTHER;
      response.result.metadata[::litekernel::core::ai::MetadataKeys::ERROR] = e.what();
      setState(RequestState::FAILED);
    }
  }

  // The backend watches the scope and stops the model.
  void cancel() override {
    if (auto scope = cancellation()) scope->cancel();
  }
};

}  // namespace litekernel::ai::runtime
