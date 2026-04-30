struct UnloadModelStep: FlowStep {

    let name = "lifecycle.unload_model"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        guard let key = ctx.data[ContextKeys.engineKey] as? String else {
            return StepResult(
                stepName:   "unload_model",
                stepType:   name,
                durationMs: 0,
                passed:     false,
                error:      "No engine_key in context — run load_model first"
            )
        }

        await EngineHolder.shared.unload(key: key)
        ctx.data.removeValue(forKey: ContextKeys.engineKey)
        ctx.data.removeValue(forKey: ContextKeys.enginePath)

        return StepResult(
            stepName:   "unload_model",
            stepType:   name,
            durationMs: 0,
            passed:     true
        )
    }
}
