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

class SendStreamingStep : FlowStep {

    override val name = "connector.send_streaming"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val key = ctx.data[ContextKeys.ENGINE_KEY] as? String
            ?: return fail("No engine loaded — run lifecycle.load_model first")
        val engine = EngineHolder.get(key)
            ?: return fail("Engine '$key' not found in EngineHolder")

        val prompt = params["prompt"] as? String
            ?: return fail("Missing required param: prompt")

        @Suppress("UNCHECKED_CAST")
        val history     = ctx.data[ContextKeys.HISTORY] as? MutableList<ChatMessage>
            ?: return fail("No conversation — run connector.create_conversation first")
        val maxTokens   = (ctx.data[ContextKeys.CONV_MAX_TOKENS]  as? Int)   ?: 1024
        val temperature = (ctx.data[ContextKeys.CONV_TEMPERATURE] as? Float) ?: 1.0f

        val userPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = prompt }
        history.add(ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap()))

        val exec = ExecutionSettings(temperature, maxTokens, 1.0f, emptyList(), 1, emptyList())

        val responseBuilder = StringBuilder()
        var firstChunkNs    = -1L
        val tokenTimestamps = mutableListOf<Long>()
        var tokenCount      = 0
        var errorMsg: String? = null
        val latch           = CountDownLatch(1)

        val t0 = SystemClock.elapsedRealtimeNanos()
        engine.runCompletionStreaming(history, exec, object : StreamingListener {
            override fun onChunk(chunk: StreamChunk) {
                val nowNs = SystemClock.elapsedRealtimeNanos()
                if (firstChunkNs < 0) {
                    firstChunkNs = nowNs - t0
                    ctx.data[ContextKeys.STREAMING_FIRST_CHUNK_MS] = firstChunkNs / 1_000_000.0
                }
                tokenTimestamps.add(nowNs)
                responseBuilder.append(chunk.text)
                tokenCount++
                ctx.data[ContextKeys.LAST_RESPONSE] = responseBuilder.toString()
            }
            override fun onComplete(usage: TokenUsage?) { latch.countDown() }
            override fun onError(message: String) { errorMsg = message; latch.countDown() }
        })
        latch.await()
        val totalNs = SystemClock.elapsedRealtimeNanos() - t0

        if (errorMsg != null) return fail("Streaming error: $errorMsg")

        val responseText     = responseBuilder.toString().trim()
        val firstChunkMs     = firstChunkNs / 1_000_000.0
        val totalMs          = totalNs / 1_000_000.0
        val decodeMs         = totalMs - firstChunkMs
        val tokensPerSec     = if (decodeMs > 0) tokenCount * 1000.0 / decodeMs else 0.0
        val maxJitterMs      = if (tokenTimestamps.size > 1)
            tokenTimestamps.zipWithNext { a, b -> (b - a) / 1_000_000.0 }.maxOrNull() ?: 0.0
        else 0.0

        val assistPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = responseText }
        history.add(ChatMessage(ChatRole.ASSISTANT, listOf(assistPart), emptyList(), emptyMap()))

        ctx.data[ContextKeys.LAST_TTFT_MS]     = firstChunkMs
        ctx.data[ContextKeys.LAST_TOKEN_COUNT] = tokenCount
        ctx.data[ContextKeys.LAST_TOTAL_MS]    = totalMs

        return StepResult(
            stepName   = "send_streaming",
            stepType   = name,
            durationMs = totalMs,
            passed     = responseText.isNotBlank(),
            error      = if (responseText.isBlank()) "Empty streaming response" else null,
            metadata   = mapOf(
                "prompt"          to prompt,
                "first_chunk_ms"  to firstChunkMs,
                "total_ms"        to totalMs,
                "decode_ms"       to decodeMs,
                "token_count"     to tokenCount,
                "tokens_per_sec"  to tokensPerSec,
                "max_jitter_ms"   to maxJitterMs
            )
        )
    }

    private fun fail(msg: String) = StepResult(
        stepName = "send_streaming", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
