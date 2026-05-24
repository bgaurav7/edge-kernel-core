#include "InferenceSubmission.h"
#include "../host/RuntimeHost.h"
#include "../sessions/SessionCoordinator.h"
#include "../cancellation/CancellationScope.h"
#include "../scheduler/GlobalInferenceScheduler.h"
#include "../telemetry/DiagnosticsProvider.h"
#include "../telemetry/RuntimeTelemetryIds.h"

namespace cortexkernel::ai::runtime {

bool InferenceSubmission::submitStreaming(
    std::shared_ptr<IInferenceJob> job,
    const std::string& session_id,
    const std::shared_ptr<::cortexkernel::core::ai::StreamingCallback>& listener) {
  
  if (!job) {
    if (listener) listener->on_error("Failed to create inference job");
    return false;
  }

  // Phase 3: Create child cancellation scope linked to session
  if (!session_id.empty()) {
    auto logical = RuntimeHost::instance().sessions().getSession(session_id);
    if (logical) {
      auto job_scope = CancellationScope::create("inference", 
          logical->cancellation().shared_from_this());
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
      "session_id=" + session_id + " request_id=" + request_id);

  return true;
  }
}  // namespace cortexkernel::ai::runtime
