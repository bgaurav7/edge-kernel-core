// AssertFallbackStep.swift — asserts no tool was called and a text response was produced.

import Foundation

struct AssertFallbackStep: FlowStep {

    let name = "tooluse.assert_fallback"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let hasToolCall  = ctx.data[ContextKeys.toolCallData] != nil
        let lastResponse = (ctx.data[ContextKeys.lastResponse] as? String ?? "")
            .trimmingCharacters(in: .whitespacesAndNewlines)
        let passed = !hasToolCall && !lastResponse.isEmpty
        return StepResult(
            stepName:   "assert_fallback",
            stepType:   name,
            durationMs: 0,
            passed:     passed,
            error:      passed ? nil
                : hasToolCall ? "Unexpected tool call in fallback context"
                : "Expected non-empty text response but got blank",
            metadata: ["has_tool_call": hasToolCall, "response_length": lastResponse.count]
        )
    }
}
