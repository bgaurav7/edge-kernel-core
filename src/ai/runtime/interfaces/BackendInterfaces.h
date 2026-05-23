#pragma once

#include "RuntimeRequestResponse.h"
#include <absl/status/statusor.h>
#include <memory>

namespace cortexkernel::core::ai::runtime {

// ADR: cortexkernel/docs/adrs/001-runtime-extraction.md
// NOTE: These interfaces are draft design spikes; they are not wired until Phase 2.
// They will be narrowed to match what LiteRT implements (EngineKey, lease, session id).

class IInferenceJob {
public:
    virtual ~IInferenceJob() = default;
    virtual void cancel() = 0;
};

class IBackendSession {
public:
    virtual ~IBackendSession() = default;
    
    // Executes a completion synchronously.
    virtual absl::StatusOr<RuntimeResponse> execute(const RuntimeRequest& request) = 0;
    
    // Starts an asynchronous/streaming completion job.
    virtual std::shared_ptr<IInferenceJob> executeStreaming(const RuntimeRequest& request) = 0;
    
    // Reset internal session state (e.g. KV cache).
    virtual void reset() = 0;
};

class IChatBackend {
public:
    virtual ~IChatBackend() = default;
    
    // Creates a new stateless/stateful session depending on backend capabilities.
    virtual absl::StatusOr<std::shared_ptr<IBackendSession>> createSession() = 0;
};

class IModelResourcePool {
public:
    virtual ~IModelResourcePool() = default;
    
    // Acquires a backend handle (loads model if needed).
    virtual absl::StatusOr<std::shared_ptr<IChatBackend>> acquireBackend(const std::string& modelPath) = 0;
    
    // Releases or evicts models.
    virtual void evictAllIdle() = 0;
};

} // namespace cortexkernel::core::ai::runtime
