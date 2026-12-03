#pragma once

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include "RuntimeRequestResponse.h"
#include "RuntimeResult.h"

namespace edgekernel::ai::runtime {

// Lifecycle state of an inference request through the runtime.
enum class RequestState {
  CREATED,
  QUEUED,
  PREFILL,
  DECODE,
  STREAMING,
  COMPLETED,
  FAILED,
  CANCELLED
};

inline const char* toString(RequestState state) {
  switch (state) {
    case RequestState::CREATED:
      return "CREATED";
    case RequestState::QUEUED:
      return "QUEUED";
    case RequestState::PREFILL:
      return "PREFILL";
    case RequestState::DECODE:
      return "DECODE";
    case RequestState::STREAMING:
      return "STREAMING";
    case RequestState::COMPLETED:
      return "COMPLETED";
    case RequestState::FAILED:
      return "FAILED";
    case RequestState::CANCELLED:
      return "CANCELLED";
    default:
      return "UNKNOWN";
  }
}

class CancellationScope;

class IInferenceJob {
 public:
  virtual ~IInferenceJob() = default;
  virtual void execute() = 0;
  virtual void cancel() = 0;

  // Read by the caller's thread while the worker or a canceller writes it.
  RequestState state() const { return state_.load(); }
  void setState(RequestState s) { state_.store(s); }

  std::shared_ptr<CancellationScope> cancellation() const {
    return cancellation_;
  }
  void setCancellation(std::shared_ptr<CancellationScope> scope) {
    cancellation_ = std::move(scope);
  }

  std::chrono::steady_clock::time_point enqueueTime() const {
    return enqueue_time_;
  }
  void setEnqueueTime(std::chrono::steady_clock::time_point t) {
    enqueue_time_ = t;
  }

  SchedulerPriorityTier qos() const { return qos_; }
  void setQoS(SchedulerPriorityTier q) { qos_ = q; }

 private:
  std::atomic<RequestState> state_{RequestState::CREATED};
  std::shared_ptr<CancellationScope> cancellation_;
  std::chrono::steady_clock::time_point enqueue_time_;
  SchedulerPriorityTier qos_ = SchedulerPriorityTier::NORMAL;
};

class IBackendSession {
 public:
  virtual ~IBackendSession() = default;

  virtual RuntimeResponse execute(const RuntimeRequest& request) = 0;
  virtual std::shared_ptr<IInferenceJob> executeStreaming(
      const RuntimeRequest& request) = 0;
  virtual EmbeddingResult executeEmbedding(const RuntimeRequest& request) = 0;
  virtual void reset() = 0;
  virtual void cancel() = 0;
};

// Backend adapter interface. Multiple implementations can be registered with
// the ModelOrchestrator; the orchestrator selects based on capabilities and
// model format. LiteRtLmBackendAdapter is the current production
// implementation.
class IBackendAdapter {
 public:
  virtual ~IBackendAdapter() = default;

  virtual std::string backendId() const = 0;

  // Loads the model (if not already cached) and creates a session.
  // All caching/pooling is the adapter's responsibility.
  virtual std::shared_ptr<IBackendSession> createSession(
      const std::string& modelPath, const RuntimeRequest& request) = 0;

  virtual size_t loadedModelCount() const = 0;
};

}  // namespace edgekernel::ai::runtime
