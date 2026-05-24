#pragma once

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "ai/runtime/interfaces/BackendInterfaces.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"
#include "ai/runtime/state/RuntimeRequestLifecycle.h"

namespace cortexkernel::ai::runtime {

// Initial Mobile inference scheduler.
// Replaces detached threads in the backend with a runtime-managed worker.
class GlobalInferenceScheduler {
 public:
  GlobalInferenceScheduler();
  ~GlobalInferenceScheduler();

  // Non-copyable, non-movable
  GlobalInferenceScheduler(const GlobalInferenceScheduler&) = delete;
  GlobalInferenceScheduler& operator=(const GlobalInferenceScheduler&) = delete;

  // Submit an async job to the scheduler. Returns false if rejected by admission control.
  bool submit(std::shared_ptr<IInferenceJob> job);

  // Stop the scheduler (joins the worker thread).
  void shutdown();

  // Cancel all queued and active jobs.
  void cancelAll();

 private:
  void workerLoop();

  std::mutex mutex_;
  std::condition_variable cv_;
  std::deque<std::shared_ptr<IInferenceJob>> queue_;
  std::shared_ptr<IInferenceJob> active_job_;
  bool shutdown_ = false;

  // For Phase 2, a single worker thread avoids CPU/GPU oversubscription.
  std::thread worker_thread_;
};

}  // namespace cortexkernel::ai::runtime
