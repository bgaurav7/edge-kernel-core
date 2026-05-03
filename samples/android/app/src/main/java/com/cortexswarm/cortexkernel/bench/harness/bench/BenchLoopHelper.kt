package com.cortexswarm.cortexkernel.bench.harness.bench

import android.os.SystemClock
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatMessage
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatRole
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPart
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPartType
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ExecutionSettings
import com.cortexswarm.com.cortexswarm.cortexkernel.core.StreamChunk
import com.cortexswarm.com.cortexswarm.cortexkernel.core.StreamingListener
import com.cortexswarm.com.cortexswarm.cortexkernel.core.TokenUsage
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmChatCompletion
import com.cortexswarm.cortexkernel.bench.harness.MemoryMeter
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
    val userPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = prompt }
    val userMsg  = ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap())

    repeat(warmup) {
        val snapshot = baseHistory.toMutableList().also { it.add(userMsg) }
        val latch    = CountDownLatch(1)
        engine.runCompletionStreaming(snapshot, exec, object : StreamingListener {
            override fun onChunk(chunk: StreamChunk) {}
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
