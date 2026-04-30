import Foundation

struct RecordPerfMetricsStep: FlowStep {

    let name = "perf.record_metrics"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        guard let acc = ctx.data[ContextKeys.benchAccumulator] as? BenchAccumulator else {
            return StepResult(
                stepName:   "record_perf_metrics",
                stepType:   name,
                durationMs: 0,
                passed:     false,
                error:      "No accumulator — run perf.generate or perf.measure_prefill first",
                metadata:   [:]
            )
        }

        let ttft  = acc.ttftStats()
        let total = acc.totalStats()
        let tps   = acc.tokensPerSecMedian()
        let memMax = acc.memDeltaMax()

        var meta: [String: Any] = [
            "ttft_min_ms":      ttft.min,
            "ttft_median_ms":   ttft.median,
            "ttft_p95_ms":      ttft.p95,
            "ttft_max_ms":      ttft.max,
            "total_min_ms":     total.min,
            "total_median_ms":  total.median,
            "total_p95_ms":     total.p95,
            "total_max_ms":     total.max,
            "tokens_per_sec":   tps,
            "mem_delta_max_mb": memMax,
            "mem_stable":       acc.memIsStable(),
            "iterations":       acc.iterations,
            "warmup":           acc.warmup
        ]

        if let prefillMs = ctx.data[ContextKeys.benchPrefillMs] as? Double {
            meta["prefill_ms"]           = prefillMs
            meta["prefill_ms_per_token"] = ctx.data[ContextKeys.benchPrefillMsPerToken] as? Double ?? 0
        }

        DeviceInfo.toMap().forEach { meta[$0.key] = $0.value }

        ctx.data[ContextKeys.perfReport] = meta

        return StepResult(
            stepName:   "record_perf_metrics",
            stepType:   name,
            durationMs: 0,
            passed:     true,
            metadata:   meta
        )
    }
}
