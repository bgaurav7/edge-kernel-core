#pragma once

#include <array>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "ai/runtime/interfaces/BackendInterfaces.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"

namespace edgekernel::ai::runtime {

/**
 * GlobalInferenceScheduler: QoS-aware, priority-bucketed mobile inference
 * scheduler.
 *
 * Four priority tiers (SchedulerPriorityTier::REALTIME..BATCH) each have their
 * own FIFO queue.  The worker always drains the highest-priority non-empty
 * bucket first, giving strict priority ordering with natural FIFO fairness
 * within a tier.
 *
 * A single worker thread is intentional: on mobile, CPU/GPU oversubscription is
 * more harmful than the latency cost of serialisation.
 */
class GlobalInferenceScheduler {
 public:
  GlobalInferenceScheduler();
  ~GlobalInferenceScheduler();

  GlobalInferenceScheduler(const GlobalInferenceScheduler&) = delete;
  GlobalInferenceScheduler& operator=(const GlobalInferenceScheduler&) = delete;

  // Submit a job to the async worker queue. Returns false if rejected.
  bool submit(std::shared_ptr<IInferenceJob> job);

  // Execute a job synchronously on the caller's thread with admission control.
  // It runs beside the worker. A cancelled job ends in CANCELLED state and,
  // if cancelled before the start, does not run.
  // Intended for INTERACTIVE-priority sync connectors (chat/text-gen sync
  // paths). Returns false if admission is rejected or the scheduler is shut
  // down.
  bool executeSync(const std::shared_ptr<IInferenceJob>& job);

  void shutdown();
  void cancelAll();

  // Total jobs currently waiting across all priority buckets.
  size_t totalQueued() const;

 private:
  void workerLoop();
  std::shared_ptr<IInferenceJob> dequeueNextLocked();

  static constexpr int kQoSLevels = 4;

  mutable std::mutex mutex_;
  std::condition_variable cv_;
  std::array<std::deque<std::shared_ptr<IInferenceJob>>, kQoSLevels> queues_;
  size_t total_queued_ = 0;
  std::shared_ptr<IInferenceJob> active_job_;
  // Jobs running in executeSync, so cancelAll() reaches them.
  std::vector<std::shared_ptr<IInferenceJob>> sync_jobs_;
  bool shutdown_ = false;

  std::thread worker_thread_;
};

}  // namespace edgekernel::ai::runtime
