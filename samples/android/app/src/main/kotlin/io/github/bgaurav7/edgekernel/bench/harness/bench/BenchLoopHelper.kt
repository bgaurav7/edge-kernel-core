package io.github.bgaurav7.edgekernel.bench.harness.bench

import android.os.SystemClock
import io.github.bgaurav7.edgekernel.core.ai.ChatMessage
import io.github.bgaurav7.edgekernel.core.ai.ChatRole
import io.github.bgaurav7.edgekernel.core.ai.ContentPart
import io.github.bgaurav7.edgekernel.core.ai.ContentPartType
import io.github.bgaurav7.edgekernel.core.ai.ExecutionSettings
import io.github.bgaurav7.edgekernel.core.ai.StreamingChunk
import io.github.bgaurav7.edgekernel.core.ai.StreamingCallback
import io.github.bgaurav7.edgekernel.core.ai.TokenUsage
import io.github.bgaurav7.edgekernel.core.ai.litertlm.LiteRtLmChatCompletion
import io.github.bgaurav7.edgekernel.bench.harness.MemoryMeter
import java.util.concurrent.CountDownLatch

internal suspend fun runBenchLoop(
    engine: LiteRtLmChatCompletion,
    baseHistory: List<ChatMessage>,
    prompt: String,
    iterations: Int,
    warmup: Int,
    exec: ExecutionSettings
): BenchAccumulator {
    val acc     = BenchAccumulator(iterations, warmup)
    val userPart = ContentPart(ContentPartType.TEXT).also { it.text = prompt }
    val userMsg  = ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap())

    repeat(warmup) {
        val snapshot = baseHistory.toMutableList().also { it.add(userMsg) }
        val latch    = CountDownLatch(1)
        engine.runCompletionStreaming(snapshot, exec, object : StreamingCallback {
            override fun onChunk(chunk: StreamingChunk) {}
            override fun onComplete(usage: TokenUsage?) { latch.countDown() }
            override fun onError(message: String)      { latch.countDown() }
        })
        latch.await()
    }

    for (i in 0 until iterations) {
        val snapshot      = baseHistory.toMutableList().also { it.add(userMsg) }
        val memBefore     = MemoryMeter.currentMb()
        var firstChunkNs  = -1L
        var count         = 0
        val latch         = CountDownLatch(1)

        val t0 = SystemClock.elapsedRealtimeNanos()
        engine.runCompletionStreaming(snapshot, exec, object : StreamingCallback {
            override fun onChunk(chunk: StreamingChunk) {
                if (firstChunkNs < 0) firstChunkNs = SystemClock.elapsedRealtimeNanos() - t0
                count++
            }
            override fun onComplete(usage: TokenUsage?) { latch.countDown() }
            override fun onError(message: String)       { latch.countDown() }
        })
        latch.await()
        val totalNs  = SystemClock.elapsedRealtimeNanos() - t0
        val memAfter = MemoryMeter.currentMb()

        acc.record(
            ttftNs     = if (firstChunkNs > 0) firstChunkNs else totalNs,
            totalNs    = totalNs,
            tokenCount = count,
            memDeltaMb = memAfter - memBefore
        )
    }

    return acc
}
