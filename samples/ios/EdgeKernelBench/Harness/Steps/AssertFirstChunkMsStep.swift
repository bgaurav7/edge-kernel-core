import Foundation

struct AssertFirstChunkMsStep: FlowStep {
    let name = "connector.assert_first_chunk_ms"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let firstChunkMs = ctx.data[ContextKeys.streamingFirstChunkMs] as? Double ?? -1
        let maxMs        = params["max_ms"] as? Double ?? 5000
        let passed       = firstChunkMs >= 0 && firstChunkMs <= maxMs
        return StepResult(
            stepName:   "assert_first_chunk_ms",
            stepType:   name,
            durationMs: 0,
            passed:     passed,
            error:      passed ? nil :
                "first_chunk_ms=\(firstChunkMs) exceeds max_ms=\(maxMs)",
            metadata: [
                "first_chunk_ms":  firstChunkMs,
                "max_allowed_ms":  maxMs
            ]
        )
    }
}
