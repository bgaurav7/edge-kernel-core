#pragma once

#include <mutex>

namespace cortexkernel::ai::runtime {

/**
 * AdmissionController: Initial governance hook for runtime protection.
 * Phase 2: Prevents infinite queue growth and CPU/GPU oversubscription.
 */
class AdmissionController {
 public:
  AdmissionController() = default;

  /**
   * Checks if a new request can be admitted to the scheduler queue.
   * consults thermal and memory status (stubs for Phase 2).
   */
  bool admitRequest() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    // Phase 2: Basic rejection hooks
    if (isMemoryPressureHighLocked() || isThermalThrottledLocked()) {
      return false;
    }

    if (queued_count_ >= max_queue_depth_) {
      return false;
    }
    
    queued_count_++;
    return true;
  }

  /**
   * Undoes a queued_count increment if submission fails after admission.
   */
  void rollbackAdmit() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (queued_count_ > 0) {
      queued_count_--;
    }
  }

  /**
   * Marks that a request is starting execution.
   * Moves it from 'queued' to 'active' bucket.
   */
  void onBeginExecute() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (queued_count_ > 0) {
      queued_count_--;
    }
    active_count_++;
  }

  /**
   * Marks that a request has finished execution or was cancelled in queue.
   */
  void releaseRequest(bool was_executing) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (was_executing) {
      if (active_count_ > 0) {
        active_count_--;
      }
    } else {
      if (queued_count_ > 0) {
        queued_count_--;
      }
    }
  }

  // Phase 2 "Hooks" for future governors.
  bool isMemoryPressureHigh() const { 
    std::lock_guard<std::mutex> lock(mutex_);
    return isMemoryPressureHighLocked(); 
  }
  
  bool isThermalThrottled() const { 
    std::lock_guard<std::mutex> lock(mutex_);
    return isThermalThrottledLocked(); 
  }

  void setMaxQueueDepth(int depth) {
    std::lock_guard<std::mutex> lock(mutex_);
    max_queue_depth_ = depth;
  }

  int activeCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return active_count_;
  }

  int queuedCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return queued_count_;
  }

 private:
  bool isMemoryPressureHighLocked() const { return false; } // TODO: Phase 3
  bool isThermalThrottledLocked() const { return false; }   // TODO: Phase 3

  mutable std::mutex mutex_;
  int queued_count_ = 0;
  int active_count_ = 0;
  int max_queue_depth_ = 10;
};

}  // namespace cortexkernel::ai::runtime
