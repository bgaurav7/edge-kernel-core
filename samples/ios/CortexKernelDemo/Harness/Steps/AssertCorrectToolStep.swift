// AssertCorrectToolStep.swift — asserts that the pending tool call matches the expected name.

import Foundation

struct AssertCorrectToolStep: FlowStep {

    let name = "tooluse.assert_correct_tool"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        guard let expected = params["tool"] as? String else {
            return StepResult(stepName: "assert_correct_tool", stepType: name,
                              durationMs: 0, passed: false,
                              error: "Missing required param: tool", metadata: [:])
        }
        guard let callData = ctx.data[ContextKeys.toolCallData] as? ToolCallData else {
            return StepResult(stepName: "assert_correct_tool", stepType: name,
                              durationMs: 0, passed: false,
                              error: "No pending tool call in context", metadata: [:])
        }
        let passed = callData.name == expected
        return StepResult(
            stepName:   "assert_correct_tool",
            stepType:   name,
            durationMs: 0,
            passed:     passed,
            error:      passed ? nil : "Expected tool '\(expected)' but got '\(callData.name)'",
            metadata: ["expected_tool": expected, "actual_tool": callData.name]
        )
    }
}
