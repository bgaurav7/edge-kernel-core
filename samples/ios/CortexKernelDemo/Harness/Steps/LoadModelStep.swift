import QuartzCore

struct LoadModelStep: FlowStep {

    let name = "lifecycle.load_model"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let backend      = (params["backend"] as? String) ?? ctx.config.backend
        let relativePath = ctx.config.model == "default"
            ? ModelCatalog.gemma4E2b.relativePath
            : ctx.config.model

        guard ModelPathResolver.exists(relativePath) else {
            return StepResult(
                stepName:   "load_model",
                stepType:   name,
                durationMs: 0,
                passed:     false,
                error:      "Model not found: \(ModelPathResolver.resolve(relativePath))"
            )
        }

        let path = ModelPathResolver.resolve(relativePath)
        let key  = EngineHolder.shared.keyFor(path: path, backend: backend)

        let t0 = CACurrentMediaTime()
        _ = EngineHolder.shared.load(path: path, backend: backend)
        let durationMs = (CACurrentMediaTime() - t0) * 1_000

        ctx.data[ContextKeys.engineKey]  = key
        ctx.data[ContextKeys.enginePath] = path

        return StepResult(
            stepName:   "load_model",
            stepType:   name,
            durationMs: durationMs,
            passed:     true,
            metadata:   [
                "backend": backend,
                "model":   String(path.split(separator: "/").last ?? "")
            ]
        )
    }
}
