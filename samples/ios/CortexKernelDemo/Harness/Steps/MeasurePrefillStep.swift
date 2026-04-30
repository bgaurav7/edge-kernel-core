@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import QuartzCore

struct MeasurePrefillStep: FlowStep {

    let name = "perf.measure_prefill"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let t0 = CACurrentMediaTime()

        guard let key = ctx.data[ContextKeys.engineKey] as? String,
              let engine = EngineHolder.shared.get(key: key) else {
            return fail("No engine loaded — run lifecycle.load_model first")
        }

        let prompt     = params["prompt"]     as? String ?? BenchPrompts.long
        let iterations = params["iterations"] as? Int    ?? 5
        let warmup     = params["warmup"]     as? Int    ?? 1
        let maxTokens  = params["max_tokens"] as? Int    ?? 512

        let exec = ExecutionSettings(
            temperature:         Float(1.0),
            maxTokens:           Int32(maxTokens),
            topP:                1.0,
            stopSequences:       [],
            candidateCount:      1,
            tools:               [],
            toolChoice:          nil,
            constrainedDecoding: nil
        )

        let promptTokens = BenchPrompts.approxTokens(prompt)
        let userPart     = ContentPart(type: .text, text: prompt, metadata: [:])
        let acc = await runBenchLoop(engine: engine, userPart: userPart,
                                     iterations: iterations, warmup: warmup, exec: exec)

        ctx.data[ContextKeys.benchAccumulator]       = acc
        ctx.data[ContextKeys.benchPrefillMs]         = acc.ttftStats().median
        ctx.data[ContextKeys.benchPrefillMsPerToken] = promptTokens > 0
            ? acc.ttftStats().median / Double(promptTokens)
            : 0.0

        let durationMs = (CACurrentMediaTime() - t0) * 1_000
        return StepResult(
            stepName:   "measure_prefill",
            stepType:   name,
            durationMs: durationMs,
            passed:     true,
            metadata: [
                "iterations":           iterations,
                "warmup":               warmup,
                "prompt_tokens":        promptTokens,
                "prefill_ms_median":    acc.ttftStats().median,
                "prefill_ms_per_token": ctx.data[ContextKeys.benchPrefillMsPerToken] as? Double ?? 0
            ]
        )
    }

    private func fail(_ msg: String) -> StepResult {
        StepResult(stepName: "measure_prefill", stepType: name,
                   durationMs: 0, passed: false, error: msg, metadata: [:])
    }
}
