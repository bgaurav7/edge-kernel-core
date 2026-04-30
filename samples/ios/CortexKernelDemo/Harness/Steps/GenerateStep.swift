@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import QuartzCore

struct GenerateStep: FlowStep {

    let name = "connector.generate"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        guard let key = ctx.data[ContextKeys.engineKey] as? String else {
            return fail("No engine loaded — run lifecycle.load_model first")
        }
        guard let engine = EngineHolder.shared.get(key: key) else {
            return fail("Engine '\(key)' not found in EngineHolder")
        }
        guard let history = ctx.data[ContextKeys.history] as? [ChatMessage] else {
            return fail("No conversation — run connector.create_conversation first")
        }

        let prompt      = params["prompt"] as? String ?? "Tell me a fact."
        let maxTokens   = ctx.data[ContextKeys.convMaxTokens]   as? Int    ?? 1024
        let temperature = ctx.data[ContextKeys.convTemperature] as? Double ?? 1.0

        let userPart = ContentPart(type: .text, text: prompt, metadata: [:])
        var snapshot = history
        snapshot.append(ChatMessage(role: .user, parts: [userPart], toolResults: [], metadata: [:]))

        let exec = ExecutionSettings(
            temperature:         Float(temperature),
            maxTokens:           Int32(maxTokens),
            topP:                1.0,
            stopSequences:       [],
            candidateCount:      1,
            tools:               [],
            toolChoice:          nil,
            constrainedDecoding: nil
        )

        var firstChunkMs = -1.0
        var tokenCount   = 0

        let t0 = CACurrentMediaTime()
        _ = try? await runStreamingAsync(engine: engine, history: snapshot, settings: exec) { _ in
            if firstChunkMs < 0 { firstChunkMs = (CACurrentMediaTime() - t0) * 1000 }
            tokenCount += 1
        }
        let totalMs      = (CACurrentMediaTime() - t0) * 1000
        let decodeMs     = firstChunkMs >= 0 ? totalMs - firstChunkMs : 0.0
        let tokensPerSec = decodeMs > 0 ? Double(tokenCount) * 1000 / decodeMs : 0.0

        return StepResult(
            stepName:   "generate",
            stepType:   name,
            durationMs: totalMs,
            passed:     true,
            error:      nil,
            metadata: [
                "ttft_ms":        firstChunkMs,
                "total_ms":       totalMs,
                "decode_ms":      decodeMs,
                "token_count":    tokenCount,
                "tokens_per_sec": tokensPerSec
            ]
        )
    }

    private func fail(_ msg: String) -> StepResult {
        StepResult(stepName: "generate", stepType: name,
                   durationMs: 0, passed: false, error: msg, metadata: [:])
    }
}
