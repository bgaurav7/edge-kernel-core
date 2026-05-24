# Runtime Telemetry & Diagnostics

## Phase 3: Structured Observability

Phase 3 introduces canonical telemetry and diagnostics providers for the AI runtime.

- **`TelemetryManager`**: Canonical metrics accounting (TTFT, TPS, error counts).
- **`DiagnosticsProvider`**: Low-overhead trace buffer for request graphs and worker timelines.

## Key Concepts

- **Metrics**: Aggregated values (counters, gauges) used for high-level monitoring.
- **Trace Events**: Discrete timestamped events with metadata used for production debugging and crash triage.
- **Canonical IDs**: Use `telemetry/RuntimeTelemetryIds.h` for all metric and diagnostic event names. Use `telemetry/RuntimeEventSources.h` for `RuntimeEventBus` source strings.
- **Low Overhead**: Lock-guarded maps and ring buffers ensure minimal impact on the critical inference path.
