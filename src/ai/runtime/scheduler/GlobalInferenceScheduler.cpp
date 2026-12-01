#include "GlobalInferenceScheduler.h"
#include <chrono>
#include <string>
#include "../host/RuntimeHost.h"
#include "../governance/ResourceGovernor.h"
#include "../cancellation/CancellationScope.h"
#include "../telemetry/TelemetryManager.h"
#include "../telemetry/DiagnosticsProvider.h"
#include "../telemetry/RuntimeTelemetryIds.h"

namespace litekernel::ai::runtime {

GlobalInferenceScheduler::GlobalInferenceScheduler() {
  worker_thread_ = std::thread(&GlobalInferenceScheduler::workerLoop, this);
}

GlobalInferenceScheduler::~GlobalInferenceScheduler() {
  shutdown();
}

size_t GlobalInferenceScheduler::totalQueued() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return total_queued_;
}

bool GlobalInferenceScheduler::submit(std::shared_ptr<IInferenceJob> job) {
  if (!RuntimeHost::instance().governor().admitRequest()) {
    return false;
  }
  const auto scope = job->cancellation();
  const std::weak_ptr<IInferenceJob> weak_job = job;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (shutdown_) {
      RuntimeHost::instance().governor().rollbackAdmit();
      return false;
    }
    job->setEnqueueTime(std::chrono::steady_clock::now());
    job->setState(RequestState::QUEUED);

    const int bucket = static_cast<int>(job->qos());
    queues_[bucket].push_back(std::move(job));
    ++total_queued_;

    RuntimeHost::instance().telemetry().record_gauge(
        telemetry::metric::kSchedulerQueuedCount,
        static_cast<double>(total_queued_));
    if (DiagnosticsProvider::verbose_enabled()) {
      RuntimeHost::instance().diagnostics().log_event(
          telemetry::diagnostic::kSchedulerQueued,
          {{"queue_size", std::to_string(total_queued_)}});
    }
  }
  cv_.notify_one();
  // Registered outside mutex_: it runs at once if the scope is already
  // cancelled, and cancel() reaches the caller's listener.
  if (scope) {
    scope->onCancelled([weak_job]() {
      if (auto shared_job = weak_job.lock()) {
        shared_job->cancel();
      }
    });
  }
  return true;
}

bool GlobalInferenceScheduler::executeSync(std::shared_ptr<IInferenceJob> job) {
  if (!RuntimeHost::instance().governor().admitRequest()) {
    return false;
  }
  // Immediately transition to executing (not queued).
  RuntimeHost::instance().governor().onBeginExecute();
  job->setState(RequestState::PREFILL);
  job->execute();
  RuntimeHost::instance().governor().releaseRequest(true);
  return true;
}

void GlobalInferenceScheduler::shutdown() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (shutdown_) return;
    shutdown_ = true;
  }
  cv_.notify_all();
  cancelAll();
  if (worker_thread_.joinable()) {
    worker_thread_.join();
  }
}

void GlobalInferenceScheduler::cancelAll() {
  std::array<std::deque<std::shared_ptr<IInferenceJob>>, kQoSLevels> snapshot;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = 0; i < kQoSLevels; ++i) {
      snapshot[i].swap(queues_[i]);
    }
    total_queued_ = 0;
  }

  for (auto& bucket : snapshot) {
    for (auto& job : bucket) {
      job->cancel();
      job->setState(RequestState::CANCELLED);
      RuntimeHost::instance().governor().releaseRequest(false);
    }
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

std::shared_ptr<IInferenceJob> GlobalInferenceScheduler::dequeueNextLocked() {
  for (int i = 0; i < kQoSLevels; ++i) {
    if (!queues_[i].empty()) {
      auto job = std::move(queues_[i].front());
      queues_[i].pop_front();
      --total_queued_;
      return job;
    }
  }
  return nullptr;
}

void GlobalInferenceScheduler::workerLoop() {
  while (true) {
    std::shared_ptr<IInferenceJob> job;
    bool skip = false;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      cv_.wait(lock, [this] { return shutdown_ || total_queued_ > 0; });

      if (shutdown_ && total_queued_ == 0) {
        break;
      }

      job = dequeueNextLocked();
      if (!job) continue;

      RuntimeHost::instance().telemetry().record_gauge(
          telemetry::metric::kSchedulerQueuedCount,
          static_cast<double>(total_queued_));

      auto wait_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now() - job->enqueueTime());
      RuntimeHost::instance().telemetry().record_gauge(
          telemetry::metric::kSchedulerQueueWaitMs,
          static_cast<double>(wait_ms.count()));
      if (DiagnosticsProvider::verbose_enabled()) {
        RuntimeHost::instance().diagnostics().log_event(
            telemetry::diagnostic::kSchedulerDequeue,
            {{"wait_ms", std::to_string(wait_ms.count())},
             {"qos", std::to_string(static_cast<int>(job->qos()))}});
      }

      skip = job->cancellation() && job->cancellation()->isCancelled();
      if (!skip) {
        job->setState(RequestState::PREFILL);
        active_job_ = job;
      }
    }

    if (skip) {
      // The job will never run, so it must be told here even if the cancel
      // callback has not been registered yet.
      job->cancel();
      job->setState(RequestState::CANCELLED);
      RuntimeHost::instance().diagnostics().log_event(
          telemetry::diagnostic::kSchedulerSkipCancelled);
      RuntimeHost::instance().governor().releaseRequest(false);
      continue;
    }

    // Cache pressure state once per iteration to avoid double evaluation.
    RuntimeHost::instance().governor().onBeginExecute();
    RuntimeHost::instance().governor().enforceResourcePolicy();

    if (DiagnosticsProvider::verbose_enabled()) {
      RuntimeHost::instance().diagnostics().log_event(
          telemetry::diagnostic::kSchedulerExecuteStart);
    }

    if (RuntimeHost::instance().governor().should_slowdown_execution()) {
      RuntimeHost::instance().diagnostics().log_event(
          telemetry::diagnostic::kSchedulerBackpressureApplied);
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    job->execute();

    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (job->state() != RequestState::CANCELLED &&
          job->state() != RequestState::FAILED) {
        job->setState(RequestState::COMPLETED);
        if (DiagnosticsProvider::verbose_enabled()) {
          RuntimeHost::instance().diagnostics().log_event(
              telemetry::diagnostic::kSchedulerExecuteSuccess);
        }
      } else {
        RuntimeHost::instance().diagnostics().log_event(
            telemetry::diagnostic::kSchedulerExecuteTerminal,
            {{"state", std::string(toString(job->state()))}});
      }
      active_job_.reset();
    }

    RuntimeHost::instance().governor().releaseRequest(true);
  }
}

}  // namespace litekernel::ai::runtime
