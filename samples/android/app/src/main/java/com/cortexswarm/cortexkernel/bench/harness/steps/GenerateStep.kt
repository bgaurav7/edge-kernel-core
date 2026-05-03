package com.cortexswarm.cortexkernel.bench.harness.steps

import android.os.SystemClock
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatMessage
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatRole
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPart
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPartType
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ExecutionSettings
import com.cortexswarm.com.cortexswarm.cortexkernel.core.StreamChunk
import com.cortexswarm.com.cortexswarm.cortexkernel.core.StreamingListener
import com.cortexswarm.com.cortexswarm.cortexkernel.core.TokenUsage
import com.cortexswarm.cortexkernel.bench.harness.ContextKeys
import com.cortexswarm.cortexkernel.bench.harness.EngineHolder
import com.cortexswarm.cortexkernel.bench.harness.FlowContext
import com.cortexswarm.cortexkernel.bench.harness.FlowStep
import com.cortexswarm.cortexkernel.bench.harness.StepResult
import java.util.concurrent.CountDownLatch

class GenerateStep : FlowStep {

    override val name = "connector.generate"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val key = ctx.data[ContextKeys.ENGINE_KEY] as? String
            ?: return fail("No engine loaded — run lifecycle.load_model first")
        val engine = EngineHolder.get(key)
            ?: return fail("Engine '$key' not found in EngineHolder")

        val prompt  = params["prompt"] as? String ?: "Tell me a fact."
        @Suppress("UNCHECKED_CAST")
        val history = ctx.data[ContextKeys.HISTORY] as? MutableList<ChatMessage>
            ?: return fail("No conversation — run connector.create_conversation first")
        val maxTokens   = (ctx.data[ContextKeys.CONV_MAX_TOKENS]  as? Int)   ?: 1024
        val temperature = (ctx.data[ContextKeys.CONV_TEMPERATURE] as? Float) ?: 1.0f

        val userPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = prompt }
        val snapshot = history.toMutableList().also {
            it.add(ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap()))
        }

        val exec = ExecutionSettings(temperature, maxTokens, 1.0f, emptyList(), 1, emptyList())

        var firstChunkNs = -1L
        var tokenCount   = 0
        val latch        = CountDownLatch(1)

        val t0 = SystemClock.elapsedRealtimeNanos()
        engine.runCompletionStreaming(snapshot, exec, object : StreamingListener {
            override fun onChunk(chunk: StreamChunk) {
                if (firstChunkNs < 0) firstChunkNs = SystemClock.elapsedRealtimeNanos() - t0
                tokenCount++
            }
            override fun onComplete(usage: TokenUsage?) { latch.countDown() }
            override fun onError(message: String) { latch.countDown() }
        })
        latch.await()
        val totalNs = SystemClock.elapsedRealtimeNanos() - t0

        val ttftMs       = if (firstChunkNs >= 0) firstChunkNs / 1_000_000.0 else -1.0
        val totalMs      = totalNs / 1_000_000.0
        val decodeMs     = if (ttftMs >= 0) totalMs - ttftMs else 0.0
        val tokensPerSec = if (decodeMs > 0) tokenCount * 1000.0 / decodeMs else 0.0

        return StepResult(
            stepName   = "generate",
            stepType   = name,
            durationMs = totalMs,
            passed     = true,
            metadata   = mapOf(
                "ttft_ms"        to ttftMs,
                "total_ms"       to totalMs,
                "decode_ms"      to decodeMs,
                "token_count"    to tokenCount,
                "tokens_per_sec" to tokensPerSec
            )
        )
    }

    private fun fail(msg: String) = StepResult(
        stepName = "generate", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
