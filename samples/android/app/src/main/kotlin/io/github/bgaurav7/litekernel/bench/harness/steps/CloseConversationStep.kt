package io.github.bgaurav7.litekernel.bench.harness.steps

import io.github.bgaurav7.litekernel.bench.harness.ContextKeys
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.StepResult

class CloseConversationStep : FlowStep {

    override val name = "connector.close_conversation"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val hadHistory = ctx.data.containsKey(ContextKeys.HISTORY)
        ctx.data.remove(ContextKeys.HISTORY)
        ctx.data.remove(ContextKeys.CONV_MAX_TOKENS)
        ctx.data.remove(ContextKeys.CONV_TEMPERATURE)
        ctx.data.remove(ContextKeys.LAST_RESPONSE)
        ctx.data.remove(ContextKeys.LAST_TTFT_MS)
        ctx.data.remove(ContextKeys.LAST_TOKEN_COUNT)
        ctx.data.remove(ContextKeys.LAST_TOTAL_MS)
        ctx.data.remove(ContextKeys.STREAMING_FIRST_CHUNK_MS)
        return StepResult(
            stepName   = "close_conversation",
            stepType   = name,
            durationMs = 0.0,
            passed     = true,
            metadata   = mapOf("had_history" to hadHistory)
        )
    }
}
