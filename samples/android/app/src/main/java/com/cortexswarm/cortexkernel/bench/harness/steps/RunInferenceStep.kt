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

class RunInferenceStep : FlowStep {

    override val name = "backend.run_inference"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val key = ctx.data[ContextKeys.ENGINE_KEY] as? String
            ?: return fail("No engine loaded — run lifecycle.load_model first")
        val engine = EngineHolder.get(key)
            ?: return fail("Engine '$key' not found")

        val prompt    = (params["prompt"] as? String) ?: "Say hello in one sentence."
        val maxTokens = (params["max_tokens"] as? Int) ?: ctx.config.maxTokens
        val temp      = (params["temperature"] as? Double)?.toFloat() ?: ctx.config.temperature

        val userPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = prompt }
        val messages = listOf(ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap()))
        val exec     = ExecutionSettings(temp, maxTokens, 1.0f, emptyList(), 1, emptyList())

        val responseBuilder = StringBuilder()
        var firstChunkNs    = -1L
        var tokenCount      = 0
        var errorMsg: String? = null
        val latch           = CountDownLatch(1)

        val t0 = SystemClock.elapsedRealtimeNanos()
        try {
            engine.runCompletionStreaming(messages, exec, object : StreamingListener {
                override fun onChunk(chunk: StreamChunk) {
                    val nowNs = SystemClock.elapsedRealtimeNanos()
                    if (firstChunkNs < 0) firstChunkNs = nowNs - t0
                    responseBuilder.append(chunk.text)
                    tokenCount++
                }
                override fun onComplete(usage: TokenUsage?) { latch.countDown() }
                override fun onError(message: String) { errorMsg = message; latch.countDown() }
            })
        } catch (e: Throwable) {
            return fail("Backend not supported or inference error: ${e.message}")
        }
        latch.await()
        val totalNs = SystemClock.elapsedRealtimeNanos() - t0

        if (errorMsg != null) return fail("Inference error: $errorMsg")

        val totalMs      = totalNs / 1_000_000.0
        val firstChunkMs = firstChunkNs / 1_000_000.0
        val decodeMs     = totalMs - firstChunkMs
        val tokensPerSec = if (decodeMs > 0) tokenCount * 1000.0 / decodeMs else 0.0
        val responseText = responseBuilder.toString().trim()

        ctx.data[ContextKeys.LAST_TTFT_MS]            = firstChunkMs
        ctx.data[ContextKeys.LAST_TOKEN_COUNT]        = tokenCount
        ctx.data[ContextKeys.LAST_TOTAL_MS]           = totalMs
        ctx.data[ContextKeys.LAST_RESPONSE]           = responseText
        ctx.data[ContextKeys.STREAMING_FIRST_CHUNK_MS] = firstChunkMs

        return StepResult(
            stepName   = "run_inference",
            stepType   = name,
            durationMs = totalMs,
            passed     = responseText.isNotBlank(),
            error      = if (responseText.isBlank()) "Empty inference response" else null,
            metadata   = mapOf(
                "backend"        to ctx.config.backend,
                "prompt"         to prompt,
                "first_chunk_ms" to firstChunkMs,
                "total_ms"       to totalMs,
                "decode_ms"      to decodeMs,
                "token_count"    to tokenCount,
                "tokens_per_sec" to tokensPerSec
            )
        )
    }

    private fun fail(msg: String) = StepResult(
        stepName = "run_inference", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
