@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import QuartzCore

struct WarmUpStep: FlowStep {

    let name = "lifecycle.warm_up"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        guard let key = ctx.data[ContextKeys.engineKey] as? String else {
            return StepResult(
                stepName:   "warm_up",
                stepType:   name,
                durationMs: 0,
                passed:     false,
                error:      "No engine loaded — run load_model first"
            )
        }
        guard let engine = EngineHolder.shared.get(key: key) else {
            return StepResult(
                stepName:   "warm_up",
                stepType:   name,
                durationMs: 0,
                passed:     false,
                error:      "Engine '\(key)' not found in EngineHolder"
            )
        }

        let prompt  = (params["prompt"] as? String) ?? "Hi"
        let part    = ContentPart(type: .text, text: prompt, metadata: [:])
        let message = ChatMessage(role: .user, parts: [part], toolResults: [], metadata: [:])
        let exec    = ExecutionSettings(
            temperature:        0.1,
            maxTokens:          4,
            topP:               1.0,
            stopSequences:      [],
            candidateCount:     1,
            tools:              [],
            toolChoice:         nil,
            constrainedDecoding: nil
        )

        let t0 = CACurrentMediaTime()
        _ = engine.runCompletion(history: [message], settings: exec)
        let durationMs = (CACurrentMediaTime() - t0) * 1_000

        return StepResult(
            stepName:   "warm_up",
            stepType:   name,
            durationMs: durationMs,
            passed:     true,
            metadata:   ["ttft_ms": Int(durationMs)]
        )
    }
}
