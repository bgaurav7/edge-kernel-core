struct AssertBackendUsedStep: FlowStep {

    let name = "backend.assert_backend_used"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        guard let expected = params["backend"] as? String else {
            return StepResult(
                stepName:   "assert_backend_used",
                stepType:   name,
                durationMs: 0,
                passed:     false,
                error:      "Missing required param: backend"
            )
        }
        let actual = ctx.config.backend
        let passed = actual.lowercased() == expected.lowercased()
        return StepResult(
            stepName:   "assert_backend_used",
            stepType:   name,
            durationMs: 0,
            passed:     passed,
            error:      passed ? nil : "Expected backend '\(expected)' but config has '\(actual)'",
            metadata:   ["expected": expected, "actual": actual]
        )
    }
}
