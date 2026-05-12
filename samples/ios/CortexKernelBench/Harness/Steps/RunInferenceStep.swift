@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import QuartzCore

struct RunInferenceStep: FlowStep {

    let name = "backend.run_inference"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        guard let key = ctx.data[ContextKeys.engineKey] as? String else {
            return fail("No engine loaded — run lifecycle.load_model first")
        }
        guard let engine = EngineHolder.shared.get(key: key) else {
            return fail("Engine '\(key)' not found")
        }

        let prompt    = (params["prompt"] as? String) ?? "Say hello in one sentence."
        let maxTokens = (params["max_tokens"] as? Int) ?? ctx.config.maxTokens
        let temp      = (params["temperature"] as? Double).map { Float($0) } ?? ctx.config.temperature

        let userPart = ContentPart(type: .text, text: prompt, metadata: [:])
        let messages = [ChatMessage(role: .user, parts: [userPart], toolResults: [], metadata: [:])]
        let exec = ExecutionSettings(
            temperature:         temp,
            maxTokens:           Int32(maxTokens),
            topP:                1.0,
            stopSequences:       [],
            candidateCount:      1,
            tools:               [],
            toolChoice:          nil,
            constrainedDecoding: nil
        )

        var responseText = ""
        var firstChunkMs = -1.0
        var tokenCount   = 0

        let t0 = CACurrentMediaTime()
        do {
            try await runStreamingAsync(engine: engine, history: messages, settings: exec) { chunk in
                let nowMs = (CACurrentMediaTime() - t0) * 1_000
                if firstChunkMs < 0 { firstChunkMs = nowMs }
                responseText += chunk.text
                tokenCount   += 1
            }
        } catch {
            return fail("Inference error: \(error.localizedDescription)")
        }

        let totalMs      = (CACurrentMediaTime() - t0) * 1_000
        let decodeMs     = totalMs - max(0, firstChunkMs)
        let tokensPerSec = decodeMs > 0 ? Double(tokenCount) * 1_000 / decodeMs : 0.0
        let trimmed      = responseText.trimmingCharacters(in: .whitespacesAndNewlines)

        ctx.data[ContextKeys.lastTtftMs]             = firstChunkMs
        ctx.data[ContextKeys.lastTokenCount]         = tokenCount
        ctx.data[ContextKeys.lastTotalMs]            = totalMs
        ctx.data[ContextKeys.lastResponse]           = trimmed
        ctx.data[ContextKeys.streamingFirstChunkMs]  = firstChunkMs

        return StepResult(
            stepName:   "run_inference",
            stepType:   name,
            durationMs: totalMs,
            passed:     !trimmed.isEmpty,
            error:      trimmed.isEmpty ? "Empty inference response" : nil,
            metadata: [
                "backend":        ctx.config.backend,
                "prompt":         prompt,
                "first_chunk_ms": firstChunkMs,
                "total_ms":       totalMs,
                "decode_ms":      decodeMs,
                "token_count":    tokenCount,
                "tokens_per_sec": tokensPerSec
            ]
        )
    }

    private func fail(_ msg: String) -> StepResult {
        StepResult(stepName: "run_inference", stepType: name,
                   durationMs: 0, passed: false, error: msg, metadata: [:])
    }
}
