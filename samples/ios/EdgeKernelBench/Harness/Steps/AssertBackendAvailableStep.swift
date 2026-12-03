import QuartzCore

struct AssertBackendAvailableStep: FlowStep {

    let name = "backend.assert_backend_available"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        guard let backend = params["backend"] as? String else {
            return StepResult(
                stepName:   "assert_backend_available",
                stepType:   name,
                durationMs: 0,
                passed:     false,
                error:      "Missing required param: backend"
            )
        }
        let t0     = CACurrentMediaTime()
        let result = await BackendProber.shared.probe(backend: backend)
        let elapsed = (CACurrentMediaTime() - t0) * 1_000
        return StepResult(
            stepName:   "assert_backend_available",
            stepType:   name,
            durationMs: elapsed,
            passed:     result.available,
            error:      result.available ? nil : "Backend '\(backend)' not available: \(result.error ?? "")",
            metadata:   ["backend": backend, "available": result.available]
        )
    }
}
