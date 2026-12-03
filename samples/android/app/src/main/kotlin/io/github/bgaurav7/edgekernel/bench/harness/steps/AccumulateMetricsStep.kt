package io.github.bgaurav7.edgekernel.bench.harness.steps

import io.github.bgaurav7.edgekernel.bench.harness.ContextKeys
import io.github.bgaurav7.edgekernel.bench.harness.FlowContext
import io.github.bgaurav7.edgekernel.bench.harness.FlowStep
import io.github.bgaurav7.edgekernel.bench.harness.StepResult

class AccumulateMetricsStep : FlowStep {

    override val name = "backend.accumulate_metrics"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val backend  = ctx.config.backend
        val totalMs  = ctx.data[ContextKeys.LAST_TOTAL_MS]    as? Double ?: 0.0
        val ttftMs   = ctx.data[ContextKeys.LAST_TTFT_MS]     as? Double ?: 0.0
        val tokens   = ctx.data[ContextKeys.LAST_TOKEN_COUNT]  as? Int   ?: 0
        val decodeMs = totalMs - ttftMs
        val tps      = if (decodeMs > 0) tokens * 1000.0 / decodeMs else 0.0

        val accumKey = "${ContextKeys.BACKEND_METRICS}_$backend"

        @Suppress("UNCHECKED_CAST")
        val acc = ctx.data.getOrPut(accumKey) { mutableMapOf<String, MutableList<Double>>() }
            as MutableMap<String, MutableList<Double>>

        acc.getOrPut("total_ms")       { mutableListOf() }.add(totalMs)
        acc.getOrPut("ttft_ms")        { mutableListOf() }.add(ttftMs)
        acc.getOrPut("tokens_per_sec") { mutableListOf() }.add(tps)
        acc.getOrPut("token_count")    { mutableListOf() }.add(tokens.toDouble())

        val samples = acc["total_ms"] ?: emptyList()
        val runningStats = if (samples.size >= 2) {
            val sorted = samples.sorted()
            mapOf(
                "acc_min_ms"    to sorted.first(),
                "acc_median_ms" to sorted[sorted.size / 2],
                "acc_max_ms"    to sorted.last()
            )
        } else emptyMap()

        return StepResult(
            stepName   = "accumulate_metrics",
            stepType   = name,
            durationMs = 0.0,
            passed     = true,
            metadata   = mapOf(
                "backend"        to backend,
                "total_ms"       to totalMs,
                "tokens_per_sec" to tps,
                "samples"        to samples.size
            ) + runningStats
        )
    }
}
