#pragma once

#include "RuntimeRequestResponse.h"
#include <chrono>
#include <memory>
#include <string>

#include "ai/runtime/state/RuntimeRequestLifecycle.h"

namespace cortexkernel::ai::runtime {

// ADR: cortexkernel/docs/adrs/001-runtime-extraction.md
// NOTE: These interfaces are wired for backend-agnostic execution via the
// runtime scheduler and SessionCoordinator (Phase 2+).

class CancellationScope;

class IInferenceJob {
public:
    virtual ~IInferenceJob() = default;
    virtual void execute() = 0;
    virtual void cancel() = 0;

    RequestState state() const { return state_; }
    void setState(RequestState s) { state_ = s; }

    std::shared_ptr<CancellationScope> cancellation() const { return cancellation_; }
    void setCancellation(std::shared_ptr<CancellationScope> scope) {
        cancellation_ = std::move(scope);
    }

    std::chrono::steady_clock::time_point enqueueTime() const { return enqueue_time_; }
    void setEnqueueTime(std::chrono::steady_clock::time_point t) { enqueue_time_ = t; }

private:
    RequestState state_ = RequestState::CREATED;
    std::shared_ptr<CancellationScope> cancellation_;
    std::chrono::steady_clock::time_point enqueue_time_;
};
class IBackendSession {
public:
    virtual ~IBackendSession() = default;

    // Executes a completion synchronously.
    virtual RuntimeResponse execute(const RuntimeRequest& request) = 0;

    // Starts an asynchronous/streaming completion job.
    virtual std::shared_ptr<IInferenceJob> executeStreaming(const RuntimeRequest& request) = 0;

    // Reset internal session state (e.g. KV cache).
    virtual void reset() = 0;

    // Best-effort cancel of in-flight streaming work, if any.
    virtual void cancel() = 0;
};

class IChatBackend {
public:
    virtual ~IChatBackend() = default;

    // Creates a new stateless/stateful session depending on backend capabilities.
    virtual std::shared_ptr<IBackendSession> createSession() = 0;
};

class IModelResourcePool {
public:
    virtual ~IModelResourcePool() = default;

    // Acquires a backend handle (loads model if needed).
    virtual std::shared_ptr<IChatBackend> acquireBackend(const std::string& modelPath) = 0;

    // Releases or evicts models.
    virtual void evictAllIdle() = 0;
};

}  // namespace cortexkernel::ai::runtime
