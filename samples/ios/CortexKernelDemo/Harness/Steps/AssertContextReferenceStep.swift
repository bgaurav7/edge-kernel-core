import Foundation

struct AssertContextReferenceStep: FlowStep {
    let name = "connector.assert_context_reference"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let response = (ctx.data[ContextKeys.lastResponse] as? String ?? "").lowercased()
        guard let keywords = params["keywords"] as? [String] else {
            return StepResult(stepName: "assert_context_reference", stepType: name,
                durationMs: 0, passed: false,
                error: "Missing required param: keywords ([String])", metadata: [:])
        }
        let lower   = keywords.map { $0.lowercased() }
        let matched = lower.filter { response.contains($0) }
        let passed  = !matched.isEmpty
        return StepResult(
            stepName:   "assert_context_reference",
            stepType:   name,
            durationMs: 0,
            passed:     passed,
            error:      passed ? nil : "Response did not reference any of: \(keywords)",
            metadata: [
                "keywords":        keywords.joined(separator: ", "),
                "matched":         matched.joined(separator: ", "),
                "response_length": response.count
            ]
        )
    }
}
