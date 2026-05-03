package com.cortexswarm.cortexkernel.bench.harness.steps

import com.cortexswarm.cortexkernel.bench.harness.ContextKeys
import com.cortexswarm.cortexkernel.bench.harness.FlowContext
import com.cortexswarm.cortexkernel.bench.harness.FlowStep
import com.cortexswarm.cortexkernel.bench.harness.StepResult
import com.cortexswarm.cortexkernel.bench.harness.tooluse.ToolCallData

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
