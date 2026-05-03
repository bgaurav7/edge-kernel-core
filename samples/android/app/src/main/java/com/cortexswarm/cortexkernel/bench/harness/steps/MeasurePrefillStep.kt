package com.cortexswarm.cortexkernel.bench.harness.steps

import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatMessage
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ExecutionSettings
import com.cortexswarm.cortexkernel.bench.harness.ContextKeys
import com.cortexswarm.cortexkernel.bench.harness.EngineHolder
import com.cortexswarm.cortexkernel.bench.harness.FlowContext
import com.cortexswarm.cortexkernel.bench.harness.FlowStep
import com.cortexswarm.cortexkernel.bench.harness.StepResult
import com.cortexswarm.cortexkernel.bench.harness.bench.BenchPrompts
import com.cortexswarm.cortexkernel.bench.harness.bench.runBenchLoop

class MeasurePrefillStep : FlowStep {

    override val name = "perf.measure_prefill"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val key = ctx.data[ContextKeys.ENGINE_KEY] as? String
            ?: return fail("No engine loaded — run lifecycle.load_model first")
        val engine = EngineHolder.get(key)
            ?: return fail("Engine '$key' not found in EngineHolder")

        @Suppress("UNCHECKED_CAST")
        val history = ctx.data[ContextKeys.HISTORY] as? MutableList<ChatMessage>
            ?: return fail("No conversation — run connector.create_conversation first")

        val prompt       = params["prompt"] as? String ?: BenchPrompts.LONG
        val iterations   = (params["iterations"] as? Int) ?: 10
        val warmup       = (params["warmup"] as? Int) ?: 2
        val maxTokens    = (params["max_tokens"] as? Int) ?: 512
        val approxTokens = BenchPrompts.approxTokens(prompt)

        val exec = ExecutionSettings(1.0f, maxTokens, 1.0f, emptyList(), 1, emptyList())
        val acc  = runBenchLoop(engine, history, prompt, iterations, warmup, exec)

        val prefillMedianMs = acc.ttftStats().toMs().median
        val prefillPerToken = if (approxTokens > 0) prefillMedianMs.toDouble() / approxTokens else 0.0

        ctx.data[ContextKeys.BENCH_ACCUMULATOR]    = acc
        ctx.data[ContextKeys.PREFILL_MS]           = prefillMedianMs
        ctx.data[ContextKeys.PREFILL_MS_PER_TOKEN] = prefillPerToken

        val ttftMs  = acc.ttftStats().toMs()
        val totalMs = acc.totalStats().toMs()

        return StepResult(
            stepName   = "perf_measure_prefill",
            stepType   = name,
            durationMs = totalMs.median.toDouble(),
            passed     = true,
            metadata   = mapOf(
                "ttft_median_ms"       to ttftMs.median,
                "ttft_p95_ms"          to ttftMs.p95,
                "total_median_ms"      to totalMs.median,
                "total_p95_ms"         to totalMs.p95,
                "tps_median"           to acc.tokensPerSecMedian(),
                "iterations"           to iterations,
                "warmup"               to warmup,
                "mem_delta_max_mb"     to acc.memDeltaMax(),
                "prefill_ms"           to prefillMedianMs,
                "prefill_ms_per_token" to prefillPerToken,
                "prompt_approx_tokens" to approxTokens
            )
        )
    }

    private fun fail(msg: String) = StepResult(
        stepName = "perf_measure_prefill", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
