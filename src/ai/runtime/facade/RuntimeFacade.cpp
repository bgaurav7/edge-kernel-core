#include <cortexkernel/core/runtime/CortexKernelRuntime.h>
#include <cortexkernel/core/runtime/InferenceRuntime.h>
#include <cortexkernel/core/runtime/InferenceSession.h>
#include <cortexkernel/core/runtime/RuntimeDiagnostics.h>
#include <cortexkernel/core/runtime/SessionOptions.h>
#include <cortexkernel/core/runtime/SessionMetadata.h>
#include <cortexkernel/core/runtime/RuntimeSnapshot.h>
#include <cortexkernel/core/runtime/RuntimeMetrics.h>
#include <cortexkernel/core/runtime/ExecutionPriority.h>
#include <cortexkernel/core/runtime/MemoryPressureLevel.h>
#include <cortexkernel/core/runtime/RuntimeEventRecord.h>
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/sessions/SessionCoordinator.h"
#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"
#include "ai/runtime/governance/ResourceGovernor.h"
#include "ai/runtime/governance/ThermalGovernor.h"
#include "ai/runtime/governance/MemoryBudgetManager.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"
#include "ai/runtime/cancellation/CancellationScope.h"
#include "ai/runtime/telemetry/DiagnosticsProvider.h"
#include "ai/runtime/telemetry/TelemetryManager.h"
#include "ai/runtime/telemetry/RuntimeTelemetryIds.h"
#include <algorithm>
#include <unordered_map>

namespace cortexkernel::core::runtime {

namespace {

// Maps the public ExecutionPriority (DX-facing) to the internal scheduler bucket.
// REALTIME → REALTIME (highest; was mistakenly named INTERACTIVE in old code)
// INTERACTIVE → NORMAL (standard chat/UI; was NORMAL internally but INTERACTIVE publicly)
// BACKGROUND → BACKGROUND (same semantics both sides)
::cortexkernel::ai::runtime::SchedulerPriorityTier toSchedulerPriority(ExecutionPriority priority) {
    namespace sched = ::cortexkernel::ai::runtime;
    switch (priority) {
        case ExecutionPriority::REALTIME:    return sched::SchedulerPriorityTier::REALTIME;
        case ExecutionPriority::INTERACTIVE: return sched::SchedulerPriorityTier::NORMAL;
        case ExecutionPriority::BACKGROUND:  return sched::SchedulerPriorityTier::BACKGROUND;
    }
    return sched::SchedulerPriorityTier::NORMAL;
}

MemoryPressureLevel toPublicPressureLevel(::cortexkernel::ai::runtime::MemoryPressure p) {
    switch (p) {
        case ::cortexkernel::ai::runtime::MemoryPressure::NORMAL:   return MemoryPressureLevel::NORMAL;
        case ::cortexkernel::ai::runtime::MemoryPressure::MODERATE: return MemoryPressureLevel::MODERATE;
        case ::cortexkernel::ai::runtime::MemoryPressure::HIGH:     return MemoryPressureLevel::HIGH;
        case ::cortexkernel::ai::runtime::MemoryPressure::CRITICAL: return MemoryPressureLevel::CRITICAL;
    }
    return MemoryPressureLevel::NORMAL;
}

} // namespace

// ---------------------------------------------------------------------------
// RuntimeDiagnosticsImpl
// ---------------------------------------------------------------------------

class RuntimeDiagnosticsImpl : public RuntimeDiagnostics {
public:
    RuntimeMetrics buildMetrics() const {
        auto& host = ::cortexkernel::ai::runtime::RuntimeHost::instance();
        RuntimeMetrics metrics;
        metrics.active_logical_sessions =
            static_cast<int32_t>(host.sessions().activeSessionCount());
        metrics.models_loaded =
            static_cast<int32_t>(host.hasBackend() ? host.backend().loadedModelCount() : 0);
        metrics.scheduler_queue_depth =
            static_cast<int32_t>(host.scheduler().totalQueued());
        metrics.total_memory_allocated_bytes =
            static_cast<uint64_t>(host.governor().memory().getTotalUsage());

        auto telemetry_snapshot = host.telemetry().get_snapshot();
        auto ttft_it = telemetry_snapshot.find(
            ::cortexkernel::ai::runtime::telemetry::metric::kInferenceTtftMs);
        if (ttft_it != telemetry_snapshot.end())
            metrics.ttft_ms = ttft_it->second;
        auto tps_it = telemetry_snapshot.find(
            ::cortexkernel::ai::runtime::telemetry::metric::kInferenceTps);
        if (tps_it != telemetry_snapshot.end())
            metrics.tokens_per_second = tps_it->second;
        return metrics;
    }

    RuntimeSnapshot get_snapshot() override {
        auto& host = ::cortexkernel::ai::runtime::RuntimeHost::instance();
        auto metrics = buildMetrics();
        bool throttling = host.governor().thermal().shouldSlowdown() ||
                          host.governor().thermal().shouldRejectRequests();
        auto pressure = toPublicPressureLevel(host.governor().memory().getPressureState());
        auto gov_pressure = host.governor().get_pressure_state();
        bool battery_constrained =
            (gov_pressure == ::cortexkernel::ai::runtime::RuntimePressure::high ||
             gov_pressure == ::cortexkernel::ai::runtime::RuntimePressure::critical);
        bool bg_suppressed = host.governor().is_background_suppressed();
        return RuntimeSnapshot(metrics, throttling, pressure, battery_constrained, bg_suppressed);
    }

    std::vector<RuntimeEventRecord> get_recent_events(const int32_t limit) override {
        auto& host = ::cortexkernel::ai::runtime::RuntimeHost::instance();
        size_t safe_limit = static_cast<size_t>(std::max(0, std::min(limit, 100)));
        auto trace_events = host.diagnostics().get_recent_events(safe_limit);

        std::vector<RuntimeEventRecord> result;
        result.reserve(trace_events.size());
        for (auto& ev : trace_events) {
            RuntimeEventRecord rec;
            rec.name = ev.name;
            rec.timestamp_ns = static_cast<int64_t>(ev.timestamp_ns);
            // Metadata is already structured — no parse-on-read needed.
            auto sid_it = ev.metadata.find("session_id");
            if (sid_it != ev.metadata.end()) {
                rec.session_id = sid_it->second;
                ev.metadata.erase(sid_it);
            }
            rec.metadata = std::move(ev.metadata);
            result.push_back(std::move(rec));
        }
        return result;
    }
};

// ---------------------------------------------------------------------------
// InferenceSessionImpl
// ---------------------------------------------------------------------------

class InferenceSessionImpl : public InferenceSession {
public:
    explicit InferenceSessionImpl(const std::string& id,
                                  const std::string& model_path,
                                  ExecutionPriority priority,
                                  bool background)
        : id_(id), model_path_(model_path), priority_(priority),
          background_(background) {}

    ~InferenceSessionImpl() override { close(); }

    std::string get_id() const override { return id_; }

    SessionMetadata get_metadata() const override {
        auto& host = ::cortexkernel::ai::runtime::RuntimeHost::instance();
        auto logical = host.sessions().getSession(id_);

        SessionMetadata meta;
        meta.model_path = model_path_;
        meta.priority = priority_;
        meta.estimated_memory_usage_bytes = 0;
        meta.backend_id = host.hasBackend() ? host.backend().backendId() : "";
        meta.is_active = !closed_;

        if (logical && logical->getBackendSession()) {
            // Per-session estimate: KV cache allocation (proportional) +
            // a share of model weights. Using KV_CACHE as the session-local
            // budget since MODEL_WEIGHTS is shared across all sessions on
            // the same model.
            auto kv = host.governor().memory().getUsage(
                ::cortexkernel::ai::runtime::MemoryCategory::KV_CACHE);
            auto weights = host.governor().memory().getUsage(
                ::cortexkernel::ai::runtime::MemoryCategory::MODEL_WEIGHTS);
            const size_t active = std::max(1UL,
                static_cast<unsigned long>(host.sessions().activeSessionCount()));
            meta.estimated_memory_usage_bytes =
                static_cast<uint64_t>(kv + weights / active);
        }
        return meta;
    }

    void cancel() override {
        if (closed_) return;
        auto logical = ::cortexkernel::ai::runtime::RuntimeHost::instance()
                           .sessions().getSession(id_);
        if (logical) logical->cancellation().cancel();
    }

    void close() override {
        if (!closed_) {
            auto& host = ::cortexkernel::ai::runtime::RuntimeHost::instance();
            if (background_) {
                host.governor().clearBackgroundSuppressionIfNeeded(
                    host.sessions().decrementBackgroundCount());
            }
            host.sessions().destroySession(id_);
            closed_ = true;
        }
    }

private:
    std::string id_;
    std::string model_path_;
    ExecutionPriority priority_;
    bool background_ = false;
    bool closed_ = false;
};

// ---------------------------------------------------------------------------
// InferenceRuntimeImpl
// ---------------------------------------------------------------------------

class InferenceRuntimeImpl : public InferenceRuntime {
public:
    ::std::shared_ptr<InferenceSession> create_session(
        const ::std::string& model_path,
        const SessionOptions& options) override
    {
        auto& host = ::cortexkernel::ai::runtime::RuntimeHost::instance();
        host.initialize();

        auto qos = toSchedulerPriority(options.priority);

        // Resolve agent-level cancellation scope if a tag was provided.
        std::shared_ptr<::cortexkernel::ai::runtime::CancellationScope> agent_scope;
        if (options.agent_scope_tag.has_value() && !options.agent_scope_tag->empty()) {
            agent_scope = host.sessions().getOrCreateAgentScope(*options.agent_scope_tag);
        }

        auto id = host.sessions().createSession(model_path, qos, agent_scope);

        if (options.tag.has_value() && !options.tag->empty()) {
            host.diagnostics().log_event("session.created",
                                         {{"tag", *options.tag}, {"id", id}});
        }

        const bool is_background = options.background_execution;
        if (is_background) {
            host.sessions().incrementBackgroundCount();
            host.governor().set_background_suppression(true);
        }

        if (options.keep_alive_seconds.has_value() &&
            *options.keep_alive_seconds > 0 && host.hasBackend()) {
            host.backend().setIdleTimeoutHint(model_path,
                                              *options.keep_alive_seconds);
        }

        return std::make_shared<InferenceSessionImpl>(
            id, model_path, options.priority, is_background);
    }

    void cancel_agent_scope(const ::std::string& scope_tag) override {
        ::cortexkernel::ai::runtime::RuntimeHost::instance()
            .sessions().cancelAgentScope(scope_tag);
    }

    int32_t get_active_session_count() override {
        return static_cast<int32_t>(
            ::cortexkernel::ai::runtime::RuntimeHost::instance()
                .sessions().activeSessionCount());
    }

    bool is_initialized() const override {
        return ::cortexkernel::ai::runtime::RuntimeHost::instance().isInitialized();
    }

    ::std::shared_ptr<RuntimeDiagnostics> get_diagnostics() const override {
        static auto impl = std::make_shared<RuntimeDiagnosticsImpl>();
        return impl;
    }
};

// ---------------------------------------------------------------------------
// CortexKernelRuntime static accessor
// ---------------------------------------------------------------------------

std::shared_ptr<InferenceRuntime> CortexKernelRuntime::get_runtime() {
    static auto runtime = std::make_shared<InferenceRuntimeImpl>();
    return runtime;
}

} // namespace cortexkernel::core::runtime
