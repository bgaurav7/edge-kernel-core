package io.github.bgaurav7.edgekernel.bench.harness.steps

import io.github.bgaurav7.edgekernel.bench.harness.ContextKeys
import io.github.bgaurav7.edgekernel.bench.harness.FlowContext
import io.github.bgaurav7.edgekernel.bench.harness.FlowStep
import io.github.bgaurav7.edgekernel.bench.harness.StepResult

class AssertFallbackStep : FlowStep {

    override val name = "tooluse.assert_fallback"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val toolCallData  = ctx.data[ContextKeys.TOOL_CALL_DATA]
        val lastResponse  = ctx.data[ContextKeys.LAST_RESPONSE] as? String ?: ""

        val noToolCall    = toolCallData == null
        val hasResponse   = lastResponse.isNotBlank()
        val passed        = noToolCall && hasResponse

        return StepResult(
            stepName   = "assert_fallback",
            stepType   = name,
            durationMs = 0.0,
            passed     = passed,
            error      = when {
                !noToolCall  -> "Model called a tool when fallback was expected"
                !hasResponse -> "Model produced no response (blank LAST_RESPONSE)"
                else         -> null
            },
            metadata   = mapOf(
                "no_tool_call"    to noToolCall,
                "has_response"    to hasResponse,
                "response_length" to lastResponse.length
            )
        )
    }
}
