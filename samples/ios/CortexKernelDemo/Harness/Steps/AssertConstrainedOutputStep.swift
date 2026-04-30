import Foundation

struct AssertConstrainedOutputStep: FlowStep {
    let name = "connector.assert_constrained_output"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let response       = (ctx.data[ContextKeys.lastResponse] as? String ?? "").lowercased()
        let mustContain    = (params["must_contain"]     as? [String] ?? []).map { $0.lowercased() }
        let mustNotContain = (params["must_not_contain"] as? [String] ?? []).map { $0.lowercased() }
        let missing  = mustContain.filter    { !response.contains($0) }
        let present  = mustNotContain.filter {  response.contains($0) }
        let passed   = missing.isEmpty && present.isEmpty
        var errs     = [String]()
        if !missing.isEmpty { errs.append("Missing required terms: \(missing)") }
        if !present.isEmpty { errs.append("Found forbidden terms: \(present)") }
        return StepResult(
            stepName:   "assert_constrained_output",
            stepType:   name,
            durationMs: 0,
            passed:     passed,
            error:      passed ? nil : errs.joined(separator: "; "),
            metadata: [
                "must_contain":     mustContain.joined(separator: ", "),
                "must_not_contain": mustNotContain.joined(separator: ", "),
                "missing":          missing.joined(separator: ", "),
                "forbidden_found":  present.joined(separator: ", ")
            ]
        )
    }
}
