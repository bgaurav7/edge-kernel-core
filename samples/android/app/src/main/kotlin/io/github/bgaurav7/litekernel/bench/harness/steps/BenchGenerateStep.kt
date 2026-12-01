package io.github.bgaurav7.litekernel.bench.harness.steps

import io.github.bgaurav7.litekernel.core.ai.ChatMessage
import io.github.bgaurav7.litekernel.core.ai.ExecutionSettings
import io.github.bgaurav7.litekernel.bench.harness.ContextKeys
import io.github.bgaurav7.litekernel.bench.harness.EngineHolder
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.StepResult
import io.github.bgaurav7.litekernel.bench.harness.bench.BenchPrompts
import io.github.bgaurav7.litekernel.bench.harness.bench.runBenchLoop

class BenchGenerateStep : FlowStep {

    override val name = "perf.generate"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val key = ctx.data[ContextKeys.ENGINE_KEY] as? String
            ?: return fail("No engine loaded — run lifecycle.load_model first")
        val engine = EngineHolder.get(key)
            ?: return fail("Engine '$key' not found in EngineHolder")

        @Suppress("UNCHECKED_CAST")
        val history = ctx.data[ContextKeys.HISTORY] as? MutableList<ChatMessage>
            ?: return fail("No conversation — run connector.create_conversation first")

        val prompt     = params["prompt"] as? String ?: BenchPrompts.SHORT
        val iterations = (params["iterations"] as? Int) ?: 10
        val warmup     = (params["warmup"] as? Int) ?: 2
        val maxTokens  = (params["max_tokens"] as? Int) ?: 512

        val exec = ExecutionSettings(1.0f, maxTokens, 1.0f, emptyList(), 1, emptyList())
        val acc  = runBenchLoop(engine, history, prompt, iterations, warmup, exec)

        ctx.data[ContextKeys.BENCH_ACCUMULATOR] = acc

        val ttftMs  = acc.ttftStats().toMs()
        val totalMs = acc.totalStats().toMs()

        return StepResult(
            stepName   = "perf_generate",
            stepType   = name,
            durationMs = totalMs.median.toDouble(),
            passed     = true,
            metadata   = mapOf(
                "ttft_median_ms"   to ttftMs.median,
                "ttft_p95_ms"      to ttftMs.p95,
                "total_median_ms"  to totalMs.median,
                "total_p95_ms"     to totalMs.p95,
                "tps_median"       to acc.tokensPerSecMedian(),
                "iterations"       to iterations,
                "warmup"           to warmup,
                "mem_delta_max_mb" to acc.memDeltaMax()
            )
        )
    }

    private fun fail(msg: String) = StepResult(
        stepName = "perf_generate", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
