package com.cortexswarm.cortexkernel.demo.harness.steps

import com.cortexswarm.cortexkernel.demo.harness.ContextKeys
import com.cortexswarm.cortexkernel.demo.harness.FlowContext
import com.cortexswarm.cortexkernel.demo.harness.FlowStep
import com.cortexswarm.cortexkernel.demo.harness.StepResult

class AccumulateMetricsStep : FlowStep {

    override val name = "backend.accumulate_metrics"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val backend  = ctx.config.backend
        val totalMs  = ctx.data[ContextKeys.LAST_TOTAL_MS]    as? Double ?: 0.0
        val ttftMs   = ctx.data[ContextKeys.LAST_TTFT_MS]     as? Double ?: 0.0
        val tokens   = ctx.data[ContextKeys.LAST_TOKEN_COUNT]  as? Int   ?: 0
        val decodeMs = totalMs - ttftMs
        val tps      = if (decodeMs > 0) tokens * 1000.0 / decodeMs else 0.0

        @Suppress("UNCHECKED_CAST")
        val accumKey = "bench_metrics_$backend"
        val acc = ctx.data.getOrPut(accumKey) { mutableMapOf<String, MutableList<Double>>() }
            as MutableMap<String, MutableList<Double>>

        acc.getOrPut("total_ms")       { mutableListOf() }.add(totalMs)
        acc.getOrPut("ttft_ms")        { mutableListOf() }.add(ttftMs)
        acc.getOrPut("tokens_per_sec") { mutableListOf() }.add(tps)
        acc.getOrPut("token_count")    { mutableListOf() }.add(tokens.toDouble())

        return StepResult(
            stepName   = "accumulate_metrics",
            stepType   = name,
            durationMs = 0.0,
            passed     = true,
            metadata   = mapOf(
                "backend"        to backend,
                "total_ms"       to totalMs,
                "tokens_per_sec" to tps,
                "samples"        to (acc["total_ms"]?.size ?: 0)
            )
        )
    }
}
