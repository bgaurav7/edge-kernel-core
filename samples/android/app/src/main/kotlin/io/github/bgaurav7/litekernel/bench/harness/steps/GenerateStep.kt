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
import io.github.bgaurav7.litekernel.bench.harness.StepResult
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

        val userPart = ContentPart(ContentPartType.TEXT).also { it.text = prompt }
        val snapshot = history.toMutableList().also {
            it.add(ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap()))
        }

        val exec = ExecutionSettings(temperature, maxTokens, 1.0f, emptyList(), 1, emptyList())

        var firstChunkNs = -1L
        var tokenCount   = 0
        val latch        = CountDownLatch(1)

        val t0 = SystemClock.elapsedRealtimeNanos()
        engine.runCompletionStreaming(snapshot, exec, object : StreamingCallback {
            override fun onChunk(chunk: StreamingChunk) {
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
