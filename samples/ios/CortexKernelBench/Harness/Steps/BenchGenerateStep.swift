@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import QuartzCore

struct BenchGenerateStep: FlowStep {

    let name = "perf.generate"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let t0 = CACurrentMediaTime()

        guard let key = ctx.data[ContextKeys.engineKey] as? String,
              let engine = EngineHolder.shared.get(key: key) else {
            return fail("No engine loaded — run lifecycle.load_model first")
        }

        let prompt     = params["prompt"]     as? String ?? BenchPrompts.short
        let iterations = params["iterations"] as? Int    ?? 10
        let warmup     = params["warmup"]     as? Int    ?? 2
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

        let userPart = ContentPart(type: .text, text: prompt, metadata: [:])
        let acc = await runBenchLoop(engine: engine, userPart: userPart,
                                     iterations: iterations, warmup: warmup, exec: exec)

        ctx.data[ContextKeys.benchAccumulator] = acc

        let durationMs = (CACurrentMediaTime() - t0) * 1_000
        return StepResult(
            stepName:   "bench_generate",
            stepType:   name,
            durationMs: durationMs,
            passed:     true,
            metadata: [
                "iterations":      iterations,
                "warmup":          warmup,
                "prompt_tokens":   BenchPrompts.approxTokens(prompt),
                "ttft_median_ms":  acc.ttftStats().median,
                "total_median_ms": acc.totalStats().median,
                "tokens_per_sec":  acc.tokensPerSecMedian()
            ]
        )
    }

    private func fail(_ msg: String) -> StepResult {
        StepResult(stepName: "bench_generate", stepType: name,
                   durationMs: 0, passed: false, error: msg, metadata: [:])
    }
}
