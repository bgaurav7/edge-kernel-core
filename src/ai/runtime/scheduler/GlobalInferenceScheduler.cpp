#include "GlobalInferenceScheduler.h"
#include "../host/RuntimeHost.h"
#include "../governance/AdmissionController.h"
#include "../governance/ResourceGovernor.h"
#include "../cancellation/CancellationScope.h"
#include "../telemetry/TelemetryManager.h"
#include "../telemetry/DiagnosticsProvider.h"
#include "../telemetry/RuntimeTelemetryIds.h"

namespace cortexkernel::ai::runtime {

GlobalInferenceScheduler::GlobalInferenceScheduler() {
  worker_thread_ = std::thread(&GlobalInferenceScheduler::workerLoop, this);
}

GlobalInferenceScheduler::~GlobalInferenceScheduler() {
  shutdown();
}

bool GlobalInferenceScheduler::submit(std::shared_ptr<IInferenceJob> job) {
  if (!RuntimeHost::instance().admission().admitRequest()) {
    return false;
  }
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (shutdown_) {
      RuntimeHost::instance().admission().rollbackAdmit();
      return false;
    }
    job->setEnqueueTime(std::chrono::steady_clock::now());
    job->setState(RequestState::QUEUED);
    
    // Phase 3: Wire scope cancellation to job cancellation
    if (job->cancellation()) {
        std::weak_ptr<IInferenceJob> weak_job = job;
        job->cancellation()->onCancelled([weak_job]() {
            if (auto shared_job = weak_job.lock()) {
                shared_job->cancel();
            }
        });
    }

    queue_.push_back(std::move(job));
    RuntimeHost::instance().telemetry().record_gauge(
        telemetry::metric::kSchedulerQueuedCount,
        static_cast<double>(queue_.size()));
    RuntimeHost::instance().diagnostics().log_event(
        telemetry::diagnostic::kSchedulerQueued,
        "queue_size=" + std::to_string(queue_.size()));
  }
  cv_.notify_one();
  return true;
}

void GlobalInferenceScheduler::shutdown() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (shutdown_) return;
    shutdown_ = true;
  }
  cv_.notify_all();
  
  // cancelAll can be outside the shutdown lock, it has its own lock.
  cancelAll();

  if (worker_thread_.joinable()) {
    worker_thread_.join();
  }
}

void GlobalInferenceScheduler::cancelAll() {
  std::deque<std::shared_ptr<IInferenceJob>> to_cancel;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    to_cancel.swap(queue_);
    // active_job_ is handled separately to avoid holding lock during cancel()
  }

  // Release admission slots for all queued jobs
  for (auto& job : to_cancel) {
    job->cancel();
    job->setState(RequestState::CANCELLED);
    RuntimeHost::instance().admission().releaseRequest(false /* was_executing */);
  }
  
  std::shared_ptr<IInferenceJob> active;
  {
      std::lock_guard<std::mutex> lock(mutex_);
      active = active_job_;
  }
  
  if (active) {
    active->cancel();
    active->setState(RequestState::CANCELLED);
  }
}

void GlobalInferenceScheduler::workerLoop() {
  while (true) {
    std::shared_ptr<IInferenceJob> job;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      cv_.wait(lock, [this] { return shutdown_ || !queue_.empty(); });

      if (shutdown_ && queue_.empty()) {
        break;
      }

      job = std::move(queue_.front());
      queue_.pop_front();
      
      RuntimeHost::instance().telemetry().record_gauge(
          telemetry::metric::kSchedulerQueuedCount,
          static_cast<double>(queue_.size()));

      // Phase 3 Telemetry: Record queue wait
      auto wait_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now() - job->enqueueTime());
      RuntimeHost::instance().telemetry().record_gauge(
          telemetry::metric::kSchedulerQueueWaitMs,
          static_cast<double>(wait_ms.count()));
      
      RuntimeHost::instance().diagnostics().log_event(
          telemetry::diagnostic::kSchedulerDequeue,
          "wait_ms=" + std::to_string(wait_ms.count()));

      // Phase 3: Check for early cancellation before starting prefill.
      if (job->cancellation() && job->cancellation()->isCancelled()) {
          job->setState(RequestState::CANCELLED);
          RuntimeHost::instance().diagnostics().log_event(
              telemetry::diagnostic::kSchedulerSkipCancelled);
          RuntimeHost::instance().admission().releaseRequest(false);
          continue;
      }

      job->setState(RequestState::PREFILL);
      active_job_ = job;
    }

    // Execute the job
    RuntimeHost::instance().admission().onBeginExecute();
    RuntimeHost::instance().diagnostics().log_event(
        telemetry::diagnostic::kSchedulerExecuteStart);
    
    // Phase 3: Check thermal/memory pressure before real work
    if (RuntimeHost::instance().governor().should_slowdown_execution()) {
        RuntimeHost::instance().diagnostics().log_event(
            telemetry::diagnostic::kSchedulerBackpressureApplied);
        // Simple backoff for mobile thermal safety
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    job->execute();
    
    {
      std::lock_guard<std::mutex> lock(mutex_);
      // Only promote to COMPLETED if not already in a terminal state (FAILED/CANCELLED).
      if (job->state() != RequestState::CANCELLED && 
          job->state() != RequestState::FAILED) {
          job->setState(RequestState::COMPLETED);
          RuntimeHost::instance().diagnostics().log_event(
              telemetry::diagnostic::kSchedulerExecuteSuccess);
      } else {
          RuntimeHost::instance().diagnostics().log_event(
              telemetry::diagnostic::kSchedulerExecuteTerminal,
              "state=" + std::string(toString(job->state())));
      }
      active_job_.reset();
    }
    
    RuntimeHost::instance().admission().releaseRequest(true /* was_executing */);
  }
}

}  // namespace cortexkernel::ai::runtime
