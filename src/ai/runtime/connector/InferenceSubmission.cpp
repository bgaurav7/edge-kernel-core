#include "InferenceSubmission.h"
#include <atomic>
#include <cstdint>
#include "../host/RuntimeHost.h"
#include "../sessions/SessionCoordinator.h"
#include "../cancellation/CancellationScope.h"
#include "../scheduler/GlobalInferenceScheduler.h"
#include "../telemetry/DiagnosticsProvider.h"
#include "../telemetry/RuntimeTelemetryIds.h"

namespace litekernel::ai::runtime {

bool InferenceSubmission::submitStreaming(
    std::shared_ptr<IInferenceJob> job,
    const std::string& session_id,
    const std::shared_ptr<::litekernel::core::ai::StreamingCallback>& listener) {
  
  if (!job) {
    if (listener) listener->on_error("Failed to create inference job");
    return false;
  }

  // Propagate QoS from RuntimeRequest if the job hasn't already set it.
  // The job is created by the backend session which has access to the request,
  // so qos is expected to already be set; this is a safety fallback.
  // (Callers that need explicit control call job->setQoS() before submitting.)

  // Create a child cancellation scope linked to the session.
  if (!session_id.empty()) {
    auto logical = RuntimeHost::instance().sessions().getSession(session_id);
    if (logical) {
      auto job_scope = CancellationScope::create(
          "inference", logical->cancellation().shared_from_this());
      job->setCancellation(std::move(job_scope));
    }
  }

  if (!RuntimeHost::instance().scheduler().submit(std::move(job))) {
    if (listener) listener->on_error("Request rejected by admission control: queue full or high pressure");
    return false;
  }

  static std::atomic<uint64_t> request_counter{0};
  std::string request_id = std::to_string(++request_counter);

  RuntimeHost::instance().diagnostics().log_event(
      telemetry::diagnostic::kSubmissionStreamingStart,
      {{"session_id", session_id}, {"request_id", request_id}});

  return true;
  }
}  // namespace litekernel::ai::runtime
