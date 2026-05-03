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
import com.cortexswarm.cortexkernel.bench.harness.ModelPathResolver
import com.cortexswarm.cortexkernel.bench.harness.StepResult
import java.util.concurrent.CountDownLatch

class SendMessageStep : FlowStep {

    override val name = "connector.send_message"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val key = ctx.data[ContextKeys.ENGINE_KEY] as? String
            ?: return fail("No engine loaded — run lifecycle.load_model first")
        val engine = EngineHolder.get(key)
            ?: return fail("Engine '$key' not found in EngineHolder")

        val prompt = params["prompt"] as? String
            ?: return fail("Missing required param: prompt")

        @Suppress("UNCHECKED_CAST")
        val history    = ctx.data[ContextKeys.HISTORY] as? MutableList<ChatMessage>
            ?: return fail("No conversation — run connector.create_conversation first")
        val maxTokens  = (ctx.data[ContextKeys.CONV_MAX_TOKENS]  as? Int)   ?: 1024
        val temperature = (ctx.data[ContextKeys.CONV_TEMPERATURE] as? Float) ?: 1.0f

        val userPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = prompt }
        val userMsg  = ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap())
        history.add(userMsg)

        val exec = ExecutionSettings(temperature, maxTokens, 1.0f, emptyList(), 1, emptyList())

        val responseBuilder = StringBuilder()
        var firstChunkNs    = -1L
        var tokenCount      = 0
        var errorMsg: String? = null
        val latch           = CountDownLatch(1)

        val t0 = SystemClock.elapsedRealtimeNanos()
        engine.runCompletionStreaming(history, exec, object : StreamingListener {
            override fun onChunk(chunk: StreamChunk) {
                if (firstChunkNs < 0) firstChunkNs = SystemClock.elapsedRealtimeNanos() - t0
                responseBuilder.append(chunk.text)
                tokenCount++
            }
            override fun onComplete(usage: TokenUsage?) { latch.countDown() }
            override fun onError(message: String) { errorMsg = message; latch.countDown() }
        })
        latch.await()
        val totalNs = SystemClock.elapsedRealtimeNanos() - t0

        if (errorMsg != null) return fail("Streaming error: $errorMsg")

        val responseText = responseBuilder.toString().trim()
        val ttftMs       = firstChunkNs / 1_000_000.0
        val totalMs      = totalNs / 1_000_000.0
        val decodeMs     = totalMs - ttftMs
        val tokensPerSec = if (decodeMs > 0) tokenCount * 1000.0 / decodeMs else 0.0

        val assistPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = responseText }
        history.add(ChatMessage(ChatRole.ASSISTANT, listOf(assistPart), emptyList(), emptyMap()))

        ctx.data[ContextKeys.LAST_RESPONSE]    = responseText
        ctx.data[ContextKeys.LAST_TTFT_MS]     = ttftMs
        ctx.data[ContextKeys.LAST_TOKEN_COUNT] = tokenCount
        ctx.data[ContextKeys.LAST_TOTAL_MS]    = totalMs

        return StepResult(
            stepName   = "send_message",
            stepType   = name,
            durationMs = totalMs,
            passed     = responseText.isNotBlank(),
            error      = if (responseText.isBlank()) "Empty response from model" else null,
            metadata   = mapOf(
                "prompt"          to prompt,
                "prompt_length"   to prompt.length,
                "response_length" to responseText.length,
                "ttft_ms"         to ttftMs,
                "total_ms"        to totalMs,
                "decode_ms"       to decodeMs,
                "token_count"     to tokenCount,
                "tokens_per_sec"  to tokensPerSec
            )
        )
    }

    private fun fail(msg: String) = StepResult(
        stepName = "send_message", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
