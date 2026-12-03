import Foundation

struct AssertContainsStep: FlowStep {
    let name = "connector.assert_contains"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let response = ctx.data[ContextKeys.lastResponse] as? String ?? ""
        guard let expected = params["expected"] as? String else {
            return StepResult(stepName: "assert_contains", stepType: name,
                durationMs: 0, passed: false,
                error: "Missing required param: expected", metadata: [:])
        }
        let caseSensitive = params["case_sensitive"] as? Bool ?? false
        let actual  = caseSensitive ? response : response.lowercased()
        let needle  = caseSensitive ? expected : expected.lowercased()
        let passed  = actual.contains(needle)
        let preview = String(response.prefix(200)) + (response.count > 200 ? "…" : "")
        return StepResult(
            stepName:   "assert_contains",
            stepType:   name,
            durationMs: 0,
            passed:     passed,
            error:      passed ? nil :
                "Expected response to contain \"\(expected)\" (case_sensitive=\(caseSensitive)). Got: \"\(preview)\"",
            metadata: [
                "expected":        expected,
                "case_sensitive":  caseSensitive,
                "response_length": response.count
            ]
        )
    }
}
