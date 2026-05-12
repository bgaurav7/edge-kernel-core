struct SelectBackendStep: FlowStep {

    let name = "backend.select"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let requested = (params["backend"] as? String) ?? ctx.config.backend
        let probeFirst = (params["probe"] as? Bool) ?? false

        if probeFirst {
            let result = await BackendProber.shared.probe(backend: requested)
            if !result.available {
                return StepResult(
                    stepName:   "select_backend",
                    stepType:   name,
                    durationMs: 0,
                    passed:     false,
                    error:      "Backend '\(requested)' not available: \(result.error ?? "")"
                )
            }
        }

        ctx.config.backend = requested
        return StepResult(
            stepName:   "select_backend",
            stepType:   name,
            durationMs: 0,
            passed:     true,
            metadata:   ["backend": requested]
        )
    }
}
