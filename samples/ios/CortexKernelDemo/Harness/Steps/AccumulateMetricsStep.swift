struct AccumulateMetricsStep: FlowStep {

    let name = "backend.accumulate_metrics"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let backend  = ctx.config.backend
        let totalMs  = ctx.data[ContextKeys.lastTotalMs]    as? Double ?? 0
        let ttftMs   = ctx.data[ContextKeys.lastTtftMs]     as? Double ?? 0
        let tokens   = ctx.data[ContextKeys.lastTokenCount]  as? Int ?? 0
        let decodeMs = totalMs - ttftMs
        let tps      = decodeMs > 0 ? Double(tokens) * 1_000 / decodeMs : 0.0

        let accumKey = ContextKeys.benchMetricsKey(backend: backend)
        var acc = ctx.data[accumKey] as? [String: [Double]] ?? [:]

        acc["total_ms",        default: []].append(totalMs)
        acc["ttft_ms",         default: []].append(ttftMs)
        acc["tokens_per_sec",  default: []].append(tps)
        acc["token_count",     default: []].append(Double(tokens))
        ctx.data[accumKey] = acc

        var metadata: [String: Any] = [
            "backend":        backend,
            "total_ms":       totalMs,
            "tokens_per_sec": tps,
            "samples":        acc["total_ms"]?.count ?? 0
        ]

        if let samples = acc["total_ms"], samples.count >= 2 {
            let sorted = samples.sorted()
            metadata["acc_min_ms"]    = sorted.first!
            metadata["acc_median_ms"] = sorted[sorted.count / 2]
            metadata["acc_max_ms"]    = sorted.last!
        }

        return StepResult(
            stepName:   "accumulate_metrics",
            stepType:   name,
            durationMs: 0,
            passed:     true,
            metadata:   metadata
        )
    }
}
