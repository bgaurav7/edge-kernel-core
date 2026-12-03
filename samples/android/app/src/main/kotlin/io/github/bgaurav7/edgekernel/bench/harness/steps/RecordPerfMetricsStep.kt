package io.github.bgaurav7.edgekernel.bench.harness.steps

import io.github.bgaurav7.edgekernel.bench.harness.ContextKeys
import io.github.bgaurav7.edgekernel.bench.harness.DeviceInfo
import io.github.bgaurav7.edgekernel.bench.harness.FlowContext
import io.github.bgaurav7.edgekernel.bench.harness.FlowStep
import io.github.bgaurav7.edgekernel.bench.harness.StepResult
import io.github.bgaurav7.edgekernel.bench.harness.bench.BenchAccumulator

class RecordPerfMetricsStep : FlowStep {

    override val name = "perf.record_metrics"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val acc = ctx.data[ContextKeys.BENCH_ACCUMULATOR] as? BenchAccumulator
            ?: return fail("No bench_accumulator — run perf.generate or perf.measure_prefill first")

        val ttftMs  = acc.ttftStats().toMs()
        val totalMs = acc.totalStats().toMs()
        val tps     = acc.tokensPerSecMedian()
        val memMax  = acc.memDeltaMax()
        val memStable = acc.memIsStable()

        val prefillMs       = ctx.data[ContextKeys.PREFILL_MS] as? Double ?: 0.0
        val prefillPerToken = ctx.data[ContextKeys.PREFILL_MS_PER_TOKEN] as? Double ?: 0.0
        val backend         = ctx.config.backend

        val metadata = buildMap<String, Any> {
            put("ttft_min_ms",    ttftMs.min)
            put("ttft_median_ms", ttftMs.median)
            put("ttft_p95_ms",    ttftMs.p95)
            put("ttft_max_ms",    ttftMs.max)
            put("total_min_ms",    totalMs.min)
            put("total_median_ms", totalMs.median)
            put("total_p95_ms",    totalMs.p95)
            put("total_max_ms",    totalMs.max)
            put("tps_median",     tps)
            put("mem_delta_max_mb", memMax)
            put("mem_stable",     memStable)
            put("backend",        backend)
            put("iterations",     acc.writeIndex)
            put("warmup",         acc.warmup)
            putAll(DeviceInfo.toMap())
            if (prefillMs > 0) {
                put("prefill_ms",           prefillMs)
                put("prefill_ms_per_token", prefillPerToken)
            }
        }

        return StepResult(
            stepName   = "perf_record_metrics",
            stepType   = name,
            durationMs = 0.0,
            passed     = true,
            metadata   = metadata
        )
    }

    private fun fail(msg: String) = StepResult(
        stepName = "perf_record_metrics", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
