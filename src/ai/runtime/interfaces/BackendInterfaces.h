#pragma once

#include "RuntimeRequestResponse.h"
#include "absl/status/statusor.h"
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

    InferenceQoS qos() const { return qos_; }
    void setQoS(InferenceQoS q) { qos_ = q; }

private:
    RequestState state_ = RequestState::CREATED;
    std::shared_ptr<CancellationScope> cancellation_;
    std::chrono::steady_clock::time_point enqueue_time_;
    InferenceQoS qos_ = InferenceQoS::NORMAL;
};
class IBackendSession {
public:
    virtual ~IBackendSession() = default;

    // Executes a completion synchronously.
    virtual RuntimeResponse execute(const RuntimeRequest& request) = 0;

    // Starts an asynchronous/streaming completion job.
    virtual std::shared_ptr<IInferenceJob> executeStreaming(const RuntimeRequest& request) = 0;

    // Executes an embedding generation synchronously.
    virtual absl::StatusOr<std::vector<float>> executeEmbedding(const RuntimeRequest& request) = 0;

    // Reset internal session state (e.g. KV cache).
    virtual void reset() = 0;

    // Best-effort cancel of in-flight streaming work, if any.
    virtual void cancel() = 0;
};

/**
 * IBackendModel: Represents an opaque, loaded model resource in memory.
 * Backend-specific implementations (LiteRT Engine, llama.cpp context, etc)
 * implement this to participate in runtime orchestration.
 */
class IBackendModel {
public:
    virtual ~IBackendModel() = default;

    // Unique identifier for the model (e.g. file path).
    virtual std::string modelId() const = 0;

    // Estimated memory footprint in bytes.
    virtual size_t memoryUsageBytes() const = 0;
};

struct BackendCapabilities;

/**
 * IBackendAdapter: High-level backend implementation provider.
 * Responsible for loading models and creating sessions.
 */
class IBackendAdapter {
public:
    virtual ~IBackendAdapter() = default;

    // Unique backend ID (e.g. "litertlm", "llamacpp").
    virtual std::string backendId() const = 0;

    // Returns the capabilities of this backend.
    virtual const BackendCapabilities& capabilities() const = 0;

    // Synchronously or asynchronously loads a model.
    virtual std::shared_ptr<IBackendModel> loadModel(
        const std::string& modelPath, const RuntimeRequest& request) = 0;

    // Creates a session from a loaded model.
    virtual std::shared_ptr<IBackendSession> createSession(std::shared_ptr<IBackendModel> model) = 0;
};

}  // namespace cortexkernel::ai::runtime
