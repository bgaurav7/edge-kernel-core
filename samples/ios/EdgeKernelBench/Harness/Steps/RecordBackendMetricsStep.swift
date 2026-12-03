struct RecordBackendMetricsStep: FlowStep {

    let name = "backend.record_metrics"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let backend      = ctx.config.backend
        let ttftMs       = ctx.data[ContextKeys.lastTtftMs]    as? Double ?? 0
        let totalMs      = ctx.data[ContextKeys.lastTotalMs]   as? Double ?? 0
        let tokenCount   = ctx.data[ContextKeys.lastTokenCount] as? Int ?? 0
        let decodeMs     = totalMs - ttftMs
        let tokensPerSec = decodeMs > 0 ? Double(tokenCount) * 1_000 / decodeMs : 0.0
        let label        = (params["label"] as? String) ?? backend

        var metricsStore = ctx.data[ContextKeys.backendMetrics] as? [String: Any] ?? [:]
        metricsStore[label] = [
            "backend":        backend,
            "ttft_ms":        ttftMs,
            "total_ms":       totalMs,
            "token_count":    tokenCount,
            "tokens_per_sec": tokensPerSec,
            "device":         DeviceInfo.toMap()
        ]
        ctx.data[ContextKeys.backendMetrics] = metricsStore

        return StepResult(
            stepName:   "record_backend_metrics",
            stepType:   name,
            durationMs: 0,
            passed:     true,
            metadata: [
                "label":          label,
                "backend":        backend,
                "ttft_ms":        ttftMs,
                "total_ms":       totalMs,
                "token_count":    tokenCount,
                "tokens_per_sec": tokensPerSec
            ]
        )
    }
}
