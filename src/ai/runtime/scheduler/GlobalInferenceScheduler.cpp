#include "GlobalInferenceScheduler.h"
#include "../host/RuntimeHost.h"
#include "../governance/AdmissionController.h"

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
    job->setState(RequestState::QUEUED);
    queue_.push_back(std::move(job));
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
  std::lock_guard<std::mutex> lock(mutex_);
  
  // Release admission slots for all queued jobs
  for (auto& job : queue_) {
    job->cancel();
    job->setState(RequestState::CANCELLED);
    RuntimeHost::instance().admission().releaseRequest(false /* was_executing */);
  }
  queue_.clear();
  
  if (active_job_) {
    active_job_->cancel();
    active_job_->setState(RequestState::CANCELLED);
    // releaseRequest(true) will be called by worker thread or must be handled if thread joined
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
      job->setState(RequestState::PREFILL);
      active_job_ = job;
    }

    // Execute the job
    RuntimeHost::instance().admission().onBeginExecute();
    job->execute();
    
    {
      std::lock_guard<std::mutex> lock(mutex_);
      // Only promote to COMPLETED if not already in a terminal state (FAILED/CANCELLED).
      if (job->state() != RequestState::CANCELLED && 
          job->state() != RequestState::FAILED) {
          job->setState(RequestState::COMPLETED);
      }
      active_job_.reset();
    }
    
    RuntimeHost::instance().admission().releaseRequest(true /* was_executing */);
  }
}

}  // namespace cortexkernel::ai::runtime
