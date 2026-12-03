package io.github.bgaurav7.edgekernel.bench.harness.steps

import android.os.SystemClock
import io.github.bgaurav7.edgekernel.core.ai.ChatMessage
import io.github.bgaurav7.edgekernel.core.ai.ChatRole
import io.github.bgaurav7.edgekernel.core.ai.ContentPart
import io.github.bgaurav7.edgekernel.core.ai.ContentPartType
import io.github.bgaurav7.edgekernel.core.ai.ExecutionSettings
import io.github.bgaurav7.edgekernel.core.ai.FinishReason
import io.github.bgaurav7.edgekernel.core.ai.StreamingChunk
import io.github.bgaurav7.edgekernel.core.ai.StreamingCallback
import io.github.bgaurav7.edgekernel.core.ai.TokenUsage
import io.github.bgaurav7.edgekernel.bench.harness.ContextKeys
import io.github.bgaurav7.edgekernel.bench.harness.EngineHolder
import io.github.bgaurav7.edgekernel.bench.harness.FlowContext
import io.github.bgaurav7.edgekernel.bench.harness.FlowStep
import io.github.bgaurav7.edgekernel.bench.harness.MemoryMeter
import io.github.bgaurav7.edgekernel.bench.harness.StepResult
import java.util.concurrent.CountDownLatch
import java.util.concurrent.atomic.AtomicLong
import java.util.concurrent.atomic.AtomicReference

/**
 * Bench step: cancel a streaming request after N tokens and measure the three
 * canonical cancel-latency metrics:
 *
 *   cancel_to_last_chunk_ms  – time from cancel() call to the CANCELLED terminal chunk
 *   cancel_to_idle_ms        – time from cancel() call to on_error firing (session idle)
 *   cancel_to_next_request_ms – time from cancel() call to the first chunk of the next request
 *
 * These metrics bound GPU/NPU drain time and validate that the session is immediately
 * reusable after cancel.
 *
 * Params:
 *   prompt          – generation prompt (default: long counting prompt)
 *   cancel_after    – cancel after this many chunks (default: 5)
 *   leak_cycles     – if > 0, run that many cancel cycles and assert memory is stable
 *   leak_threshold_mb – max allowed memory delta across leak cycles (default: 50 MB)
 */
class CancelStreamingStep : FlowStep {

    override val name = "connector.cancel_streaming"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val key = ctx.data[ContextKeys.ENGINE_KEY] as? String
            ?: return fail("No engine loaded — run lifecycle.load_model first")
        val engine = EngineHolder.get(key)
            ?: return fail("Engine '$key' not found in EngineHolder")

        val prompt       = params["prompt"] as? String
            ?: "Count very slowly from 1 to 1000, one number per line."
        val cancelAfter  = (params["cancel_after"] as? Int) ?: 5
        val leakCycles   = (params["leak_cycles"] as? Int) ?: 0
        val leakThreshMb = (params["leak_threshold_mb"] as? Long) ?: 50L

        // Build a single-turn history for every call.
        fun makeHistory(): MutableList<ChatMessage> {
            val part = ContentPart(ContentPartType.TEXT).also { it.text = prompt }
            return mutableListOf(ChatMessage(ChatRole.USER, listOf(part), emptyList(), emptyMap()))
        }

        val exec = ExecutionSettings(0.2f, 512, 0.95f, emptyList(), 1, emptyList())

        // ── Run one cancel scenario and collect all three timing metrics ──

        val cancelNs       = AtomicLong(-1L)
        val lastChunkNs    = AtomicLong(-1L)
        val idleNs         = AtomicLong(-1L)
        val errorRef       = AtomicReference<String?>(null)
        val latch          = CountDownLatch(1)
        var chunkCount     = 0
        var canceledByStep = false

        engine.runCompletionStreaming(makeHistory(), exec, object : StreamingCallback {
            override fun onChunk(chunk: StreamingChunk) {
                chunkCount++
                if (chunk.finishReason == FinishReason.CANCELLED) {
                    lastChunkNs.set(SystemClock.elapsedRealtimeNanos())
                    return
                }
                if (!canceledByStep && chunkCount >= cancelAfter) {
                    canceledByStep = true
                    cancelNs.set(SystemClock.elapsedRealtimeNanos())
                    engine.cancel()
                }
            }
            override fun onComplete(usage: TokenUsage?) {
                idleNs.set(SystemClock.elapsedRealtimeNanos())
                latch.countDown()
            }
            override fun onError(message: String) {
                idleNs.set(SystemClock.elapsedRealtimeNanos())
                errorRef.set(message)
                latch.countDown()
            }
        })
        latch.await()

        if (!canceledByStep) {
            // Generation completed before cancelAfter chunks — not an error, but warn.
            return StepResult(
                stepName = "cancel_streaming",
                stepType = name,
                durationMs = 0.0,
                passed = false,
                error = "Generation finished in $chunkCount chunks before cancel_after=$cancelAfter. Increase prompt length."
            )
        }

        val cancelToLastChunkMs = if (cancelNs.get() > 0 && lastChunkNs.get() > 0)
            (lastChunkNs.get() - cancelNs.get()) / 1_000_000.0
        else -1.0

        val cancelToIdleMs = if (cancelNs.get() > 0 && idleNs.get() > 0)
            (idleNs.get() - cancelNs.get()) / 1_000_000.0
        else -1.0

        // ── Measure cancel_to_next_request_ms ──
        val restartLatch     = CountDownLatch(1)
        val firstChunkOfNext = AtomicLong(-1L)
        val restartStartNs   = SystemClock.elapsedRealtimeNanos()

        engine.runCompletionStreaming(makeHistory(), exec, object : StreamingCallback {
            override fun onChunk(chunk: StreamingChunk) {
                if (firstChunkOfNext.get() < 0 && chunk.finishReason == null) {
                    firstChunkOfNext.set(SystemClock.elapsedRealtimeNanos())
                }
            }
            override fun onComplete(usage: TokenUsage?) { restartLatch.countDown() }
            override fun onError(message: String)       { restartLatch.countDown() }
        })
        restartLatch.await()

        val cancelToNextMs = if (cancelNs.get() > 0 && firstChunkOfNext.get() > 0)
            (firstChunkOfNext.get() - cancelNs.get()) / 1_000_000.0
        else -1.0

        val restartSucceeded = firstChunkOfNext.get() > 0

        // ── Optional leak check ──
        var leakDeltaMb = 0L
        if (leakCycles > 0) {
            val memBefore = MemoryMeter.currentMb()
            repeat(leakCycles) {
                val cycleLatch = CountDownLatch(1)
                var cycleChunks = 0
                engine.runCompletionStreaming(makeHistory(), exec, object : StreamingCallback {
                    override fun onChunk(chunk: StreamingChunk) {
                        cycleChunks++
                        if (chunk.finishReason != FinishReason.CANCELLED && cycleChunks >= cancelAfter) {
                            engine.cancel()
                        }
                    }
                    override fun onComplete(usage: TokenUsage?) { cycleLatch.countDown() }
                    override fun onError(message: String)       { cycleLatch.countDown() }
                })
                cycleLatch.await()
            }
            leakDeltaMb = MemoryMeter.currentMb() - memBefore
        }

        val leakPassed = leakCycles == 0 || leakDeltaMb <= leakThreshMb

        val passed = restartSucceeded && leakPassed

        return StepResult(
            stepName   = "cancel_streaming",
            stepType   = name,
            durationMs = cancelToIdleMs.coerceAtLeast(0.0),
            passed     = passed,
            error      = when {
                !restartSucceeded -> "Next request after cancel did not produce any chunks"
                !leakPassed -> "Memory leak: $leakDeltaMb MB over $leakCycles cycles (threshold $leakThreshMb MB)"
                else -> null
            },
            metadata   = buildMap {
                put("cancel_after_chunks",          cancelAfter)
                put("actual_chunks_before_cancel",  chunkCount)
                put("cancel_to_last_chunk_ms",      cancelToLastChunkMs)
                put("cancel_to_idle_ms",            cancelToIdleMs)
                put("cancel_to_next_request_ms",    cancelToNextMs)
                put("next_request_succeeded",       restartSucceeded)
                if (leakCycles > 0) {
                    put("leak_cycles",              leakCycles)
                    put("leak_delta_mb",            leakDeltaMb)
                }
            }
        )
    }

    private fun fail(msg: String) = StepResult(
        stepName = "cancel_streaming", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
