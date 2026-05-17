package com.cortexswarm.cortexkernel.bench.harness.steps

import com.cortexswarm.cortexkernel.bench.harness.ContextKeys
import com.cortexswarm.cortexkernel.bench.harness.FlowContext
import com.cortexswarm.cortexkernel.bench.harness.FlowStep
import com.cortexswarm.cortexkernel.bench.harness.StepResult
import com.cortexswarm.cortexkernel.bench.harness.tooluse.ToolCallData

class AssertCorrectToolStep : FlowStep {

    override val name = "tooluse.assert_correct_tool"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val expectedTool = params["tool"] as? String
            ?: return StepResult(
                stepName   = "assert_correct_tool",
                stepType   = name,
                durationMs = 0.0,
                passed     = false,
                error      = "Missing required param: tool"
            )

        val toolCallData = ctx.data[ContextKeys.TOOL_CALL_DATA] as? ToolCallData
            ?: return StepResult(
                stepName   = "assert_correct_tool",
                stepType   = name,
                durationMs = 0.0,
                passed     = false,
                error      = "No tool call data found — model did not call a tool"
            )

        val passed = toolCallData.name == expectedTool
        return StepResult(
            stepName   = "assert_correct_tool",
            stepType   = name,
            durationMs = 0.0,
            passed     = passed,
            error      = if (!passed) "Expected tool '$expectedTool' but model called '${toolCallData.name}'" else null,
            metadata   = mapOf(
                "expected_tool" to expectedTool,
                "actual_tool"   to toolCallData.name
            )
        )
    }
}
