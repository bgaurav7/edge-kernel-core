package io.github.bgaurav7.litekernel.bench.harness.steps

import android.os.SystemClock
import io.github.bgaurav7.litekernel.core.ai.ChatMessage
import io.github.bgaurav7.litekernel.core.ai.ChatRole
import io.github.bgaurav7.litekernel.core.ai.ContentPart
import io.github.bgaurav7.litekernel.core.ai.ContentPartType
import io.github.bgaurav7.litekernel.core.ai.ExecutionSettings
import io.github.bgaurav7.litekernel.core.ai.StreamingChunk
import io.github.bgaurav7.litekernel.core.ai.StreamingCallback
import io.github.bgaurav7.litekernel.core.ai.TokenUsage
import io.github.bgaurav7.litekernel.bench.harness.ContextKeys
import io.github.bgaurav7.litekernel.bench.harness.EngineHolder
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.ModelPathResolver
import io.github.bgaurav7.litekernel.bench.harness.StepResult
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

        val userPart = ContentPart(ContentPartType.TEXT).also { it.text = prompt }
        val userMsg  = ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap())
        history.add(userMsg)

        val exec = ExecutionSettings(temperature, maxTokens, 1.0f, emptyList(), 1, emptyList())

        val responseBuilder = StringBuilder()
        var firstChunkNs    = -1L
        var tokenCount      = 0
        var errorMsg: String? = null
        val latch           = CountDownLatch(1)

        val t0 = SystemClock.elapsedRealtimeNanos()
        engine.runCompletionStreaming(history, exec, object : StreamingCallback {
            override fun onChunk(chunk: StreamingChunk) {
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

        val assistPart = ContentPart(ContentPartType.TEXT).also { it.text = responseText }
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
