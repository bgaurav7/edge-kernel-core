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

size_t GlobalInferenceScheduler::totalQueued() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return total_queued_;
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

    if (job->cancellation()) {
      std::weak_ptr<IInferenceJob> weak_job = job;
      job->cancellation()->onCancelled([weak_job]() {
        if (auto shared_job = weak_job.lock()) {
          shared_job->cancel();
        }
      });
    }

    const int bucket = static_cast<int>(job->qos());
    queues_[bucket].push_back(std::move(job));
    ++total_queued_;

    RuntimeHost::instance().telemetry().record_gauge(
        telemetry::metric::kSchedulerQueuedCount,
        static_cast<double>(total_queued_));
    RuntimeHost::instance().diagnostics().log_event(
        telemetry::diagnostic::kSchedulerQueued,
        "queue_size=" + std::to_string(total_queued_));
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
      RuntimeHost::instance().admission().releaseRequest(false);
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
      RuntimeHost::instance().diagnostics().log_event(
          telemetry::diagnostic::kSchedulerDequeue,
          "wait_ms=" + std::to_string(wait_ms.count()) +
          " qos=" + std::to_string(static_cast<int>(job->qos())));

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

    RuntimeHost::instance().admission().onBeginExecute();
    RuntimeHost::instance().diagnostics().log_event(
        telemetry::diagnostic::kSchedulerExecuteStart);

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
        RuntimeHost::instance().diagnostics().log_event(
            telemetry::diagnostic::kSchedulerExecuteSuccess);
      } else {
        RuntimeHost::instance().diagnostics().log_event(
            telemetry::diagnostic::kSchedulerExecuteTerminal,
            "state=" + std::string(toString(job->state())));
      }
      active_job_.reset();
    }

    RuntimeHost::instance().admission().releaseRequest(true);
  }
}

}  // namespace cortexkernel::ai::runtime
