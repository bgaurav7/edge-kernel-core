package com.cortexswarm.cortexkernel.demo.harness.steps

import android.os.SystemClock
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatMessage
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatRole
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPart
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPartType
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ExecutionSettings
import com.cortexswarm.com.cortexswarm.cortexkernel.core.StreamChunk
import com.cortexswarm.com.cortexswarm.cortexkernel.core.StreamingListener
import com.cortexswarm.com.cortexswarm.cortexkernel.core.TokenUsage
import com.cortexswarm.cortexkernel.demo.harness.ContextKeys
import com.cortexswarm.cortexkernel.demo.harness.EngineHolder
import com.cortexswarm.cortexkernel.demo.harness.FlowContext
import com.cortexswarm.cortexkernel.demo.harness.FlowStep
import com.cortexswarm.cortexkernel.demo.harness.StepResult
import com.cortexswarm.cortexkernel.demo.harness.bench.BenchAccumulator
import com.cortexswarm.cortexkernel.demo.harness.bench.BenchPrompts
import java.util.concurrent.CountDownLatch

class MeasurePrefillStep : FlowStep {

    override val name = "perf.measure_prefill"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val key = ctx.data["engine_key"] as? String
            ?: return fail("No engine loaded — run lifecycle.load_model first")
        val engine = EngineHolder.get(key)
            ?: return fail("Engine '$key' not found in EngineHolder")

        @Suppress("UNCHECKED_CAST")
        val history = ctx.data[ContextKeys.HISTORY] as? MutableList<ChatMessage>
            ?: return fail("No conversation — run connector.create_conversation first")

        val prompt        = params["prompt"] as? String ?: BenchPrompts.LONG
        val iterations    = (params["iterations"] as? Int) ?: 10
        val warmup        = (params["warmup"] as? Int) ?: 2
        val maxTokens     = (params["max_tokens"] as? Int) ?: 512
        val approxTokens  = BenchPrompts.approxTokens(prompt)

        val exec = ExecutionSettings(1.0f, maxTokens, 1.0f, emptyList(), 1, emptyList())
        val acc  = BenchAccumulator(iterations, warmup)

        val userPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = prompt }
        val userMsg  = ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap())

        // Warmup phase
        repeat(warmup) {
            val snapshot = history.toMutableList().also { it.add(userMsg) }
            val latch    = CountDownLatch(1)
            engine.runCompletionStreaming(snapshot, exec, object : StreamingListener {
                override fun onChunk(chunk: StreamChunk) {}
                override fun onComplete(usage: TokenUsage?) { latch.countDown() }
                override fun onError(message: String)      { latch.countDown() }
            })
            latch.await()
        }

        // Measured phase
        for (i in 0 until iterations) {
            val snapshot     = history.toMutableList().also { it.add(userMsg) }
            val memBefore    = rssMemoryMb()
            var firstChunkNs = -1L
            var count        = 0
            val latch        = CountDownLatch(1)

            val t0 = SystemClock.elapsedRealtimeNanos()
            engine.runCompletionStreaming(snapshot, exec, object : StreamingListener {
                override fun onChunk(chunk: StreamChunk) {
                    if (firstChunkNs < 0) firstChunkNs = SystemClock.elapsedRealtimeNanos() - t0
                    count++
                }
                override fun onComplete(usage: TokenUsage?) { latch.countDown() }
                override fun onError(message: String)       { latch.countDown() }
            })
            latch.await()
            val totalNs  = SystemClock.elapsedRealtimeNanos() - t0
            val memAfter = rssMemoryMb()

            acc.record(
                ttftNs     = if (firstChunkNs > 0) firstChunkNs else totalNs,
                totalNs    = totalNs,
                tokenCount = count,
                memDeltaMb = memAfter - memBefore
            )
        }

        ctx.data["bench_accumulator"] = acc

        val prefillMedianMs      = acc.ttftStats().toMs().median
        val prefillPerToken      = if (approxTokens > 0) prefillMedianMs.toDouble() / approxTokens else 0.0
        ctx.data["prefill_ms"]             = prefillMedianMs
        ctx.data["prefill_ms_per_token"]   = prefillPerToken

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

    private fun rssMemoryMb(): Long =
        Runtime.getRuntime().let { it.totalMemory() - it.freeMemory() } / 1_048_576L

    private fun fail(msg: String) = StepResult(
        stepName = "perf_measure_prefill", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
