import Foundation

struct AssertNotEmptyStep: FlowStep {
    let name = "connector.assert_not_empty"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let response = (ctx.data[ContextKeys.lastResponse] as? String ?? "")
            .trimmingCharacters(in: .whitespacesAndNewlines)
        let passed = !response.isEmpty
        return StepResult(
            stepName:   "assert_not_empty",
            stepType:   name,
            durationMs: 0,
            passed:     passed,
            error:      passed ? nil : "Expected non-empty response, got blank",
            metadata: [
                "response_length": response.count,
                "ttft_ms":  ctx.data[ContextKeys.lastTtftMs]  as? Double ?? -1,
                "total_ms": ctx.data[ContextKeys.lastTotalMs] as? Double ?? -1
            ]
        )
    }
}
