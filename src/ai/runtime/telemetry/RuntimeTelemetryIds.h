#pragma once

namespace edgekernel::ai::runtime::telemetry {

// Canonical TelemetryManager metric names (gauges/counters). C++ only; not
// Gluecodium.
namespace metric {

inline constexpr const char kSchedulerQueuedCount[] = "scheduler.queued_count";
inline constexpr const char kSchedulerQueueWaitMs[] = "scheduler.queue_wait_ms";

inline constexpr const char kGovernanceThermalState[] =
    "governance.thermal_state";
inline constexpr const char kGovernanceThermalHeadroom[] =
    "governance.thermal_headroom";

inline constexpr const char kInferenceTtftMs[] = "inference.ttft_ms";
inline constexpr const char kInferenceTps[] = "inference.tps";

inline constexpr const char kModelReuseHit[] = "model.reuse_hit";
inline constexpr const char kModelReuseMiss[] = "model.reuse_miss";
inline constexpr const char kModelResidencyMs[] = "model.residency_ms";

}  // namespace metric

// Canonical DiagnosticsProvider event names (ring-buffer trace events).
namespace diagnostic {

inline constexpr const char kSchedulerQueued[] = "scheduler.queued";
inline constexpr const char kSchedulerDequeue[] = "scheduler.dequeue";
inline constexpr const char kSchedulerSkipCancelled[] =
    "scheduler.skip_cancelled";
inline constexpr const char kSchedulerExecuteStart[] =
    "scheduler.execute_start";
inline constexpr const char kSchedulerBackpressureApplied[] =
    "scheduler.backpressure_applied";
inline constexpr const char kSchedulerExecuteSuccess[] =
    "scheduler.execute_success";
inline constexpr const char kSchedulerExecuteTerminal[] =
    "scheduler.execute_terminal";

inline constexpr const char kGovernancePressureCritical[] =
    "governance.pressure_critical";

inline constexpr const char kSubmissionStreamingStart[] =
    "submission.streaming_start";

}  // namespace diagnostic

}  // namespace edgekernel::ai::runtime::telemetry
