#pragma once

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
    response = session->execute(request);
    setState(RequestState::COMPLETED);
  }

  // The backend watches the scope and stops the model.
  void cancel() override {
    if (auto scope = cancellation()) scope->cancel();
  }
};

}  // namespace litekernel::ai::runtime
