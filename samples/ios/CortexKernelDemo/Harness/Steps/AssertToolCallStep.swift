// AssertToolCallStep.swift — asserts that a tool call is pending in context.

import Foundation

struct AssertToolCallStep: FlowStep {

    let name = "tooluse.assert_tool_called"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let callData = ctx.data[ContextKeys.toolCallData] as? ToolCallData
        let passed   = callData != nil
        var meta: [String: Any] = ["tool_called": passed]
        if let cd = callData { meta["tool_name"] = cd.name }
        return StepResult(
            stepName:   "assert_tool_called",
            stepType:   name,
            durationMs: 0,
            passed:     passed,
            error:      passed ? nil : "Expected a tool call but none was made",
            metadata:   meta
        )
    }
}
