package io.github.bgaurav7.edgekernel.bench.harness.steps

import io.github.bgaurav7.edgekernel.bench.harness.ContextKeys
import io.github.bgaurav7.edgekernel.bench.harness.FlowContext
import io.github.bgaurav7.edgekernel.bench.harness.FlowStep
import io.github.bgaurav7.edgekernel.bench.harness.StepResult
import io.github.bgaurav7.edgekernel.bench.harness.tooluse.ToolCallData

class AssertToolCallStep : FlowStep {

    override val name = "tooluse.assert_tool_called"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val toolCallData = ctx.data[ContextKeys.TOOL_CALL_DATA] as? ToolCallData

        val passed = toolCallData != null
        return StepResult(
            stepName   = "assert_tool_called",
            stepType   = name,
            durationMs = 0.0,
            passed     = passed,
            error      = if (!passed) "Expected a tool call but model did not call any tool" else null,
            metadata   = if (toolCallData != null) mapOf(
                "tool_name" to toolCallData.name,
                "tool_id"   to toolCallData.id
            ) else emptyMap()
        )
    }
}
