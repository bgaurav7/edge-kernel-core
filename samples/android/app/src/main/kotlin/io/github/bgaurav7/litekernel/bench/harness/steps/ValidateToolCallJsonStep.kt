package io.github.bgaurav7.litekernel.bench.harness.steps

import io.github.bgaurav7.litekernel.bench.harness.ContextKeys
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.StepResult
import io.github.bgaurav7.litekernel.bench.harness.tooluse.ToolCallData

class ValidateToolCallJsonStep : FlowStep {

    override val name = "tooluse.validate_tool_call_json"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val requiredArgsParam = params["required_args"] as? String
            ?: return StepResult(
                stepName   = "validate_tool_call_json",
                stepType   = name,
                durationMs = 0.0,
                passed     = false,
                error      = "Missing required param: required_args"
            )

        val toolCallData = ctx.data[ContextKeys.TOOL_CALL_DATA] as? ToolCallData
            ?: return StepResult(
                stepName   = "validate_tool_call_json",
                stepType   = name,
                durationMs = 0.0,
                passed     = false,
                error      = "No tool call data found — model did not call a tool"
            )

        val requiredArgs = requiredArgsParam.split(",").map { it.trim() }.filter { it.isNotEmpty() }
        val foundKeys    = mutableListOf<String>()
        val missingKeys  = mutableListOf<String>()

        for (argKey in requiredArgs) {
            val value = toolCallData.arguments[argKey]
            if (value != null && value.isNotEmpty()) {
                foundKeys.add(argKey)
            } else {
                missingKeys.add(argKey)
            }
        }

        val passed = missingKeys.isEmpty()
        return StepResult(
            stepName   = "validate_tool_call_json",
            stepType   = name,
            durationMs = 0.0,
            passed     = passed,
            error      = if (!passed) "Tool call missing required args: ${missingKeys.joinToString(", ")}" else null,
            metadata   = mapOf(
                "tool_name"    to toolCallData.name,
                "found_keys"   to foundKeys.joinToString(", "),
                "missing_keys" to missingKeys.joinToString(", "),
                "all_args"     to toolCallData.arguments.keys.joinToString(", ")
            )
        )
    }
}
