@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import QuartzCore

struct SendStreamingStep: FlowStep {

    let name = "connector.send_streaming"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        guard let key = ctx.data[ContextKeys.engineKey] as? String else {
            return fail("No engine loaded — run lifecycle.load_model first")
        }
        guard let engine = EngineHolder.shared.get(key: key) else {
            return fail("Engine '\(key)' not found in EngineHolder")
        }
        guard let prompt = params["prompt"] as? String else {
            return fail("Missing required param: prompt")
        }
        guard var history = ctx.data[ContextKeys.history] as? [ChatMessage] else {
            return fail("No conversation — run connector.create_conversation first")
        }

        let maxTokens   = ctx.data[ContextKeys.convMaxTokens]   as? Int    ?? 1024
        let temperature = ctx.data[ContextKeys.convTemperature] as? Double ?? 1.0

        let userPart = ContentPart(type: .text, text: prompt, metadata: [:])
        history.append(ChatMessage(role: .user, parts: [userPart], toolResults: [], metadata: [:]))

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

        var responseText    = ""
        var firstChunkMs    = -1.0
        var tokenTimestamps = [Double]()
        var tokenCount      = 0

        let t0 = CACurrentMediaTime()
        do {
            try await runStreamingAsync(engine: engine, history: history, settings: exec) { chunk in
                let nowMs = (CACurrentMediaTime() - t0) * 1000
                if firstChunkMs < 0 {
                    firstChunkMs = nowMs
                    ctx.data[ContextKeys.streamingFirstChunkMs] = firstChunkMs
                }
                tokenTimestamps.append(nowMs)
                responseText += chunk.text
                tokenCount   += 1
                ctx.data[ContextKeys.lastResponse] = responseText
            }
        } catch {
            return fail("Streaming error: \(error.localizedDescription)")
        }

        let totalMs      = (CACurrentMediaTime() - t0) * 1000
        let decodeMs     = totalMs - max(0, firstChunkMs)
        let tokensPerSec = decodeMs > 0 ? Double(tokenCount) * 1000 / decodeMs : 0.0
        let maxJitterMs  = zip(tokenTimestamps, tokenTimestamps.dropFirst())
            .map { $1 - $0 }.max() ?? 0.0

        let trimmed = responseText.trimmingCharacters(in: .whitespacesAndNewlines)
        let assistPart = ContentPart(type: .text, text: trimmed, metadata: [:])
        history.append(ChatMessage(role: .assistant, parts: [assistPart], toolResults: [], metadata: [:]))
        ctx.data[ContextKeys.history] = history

        ctx.data[ContextKeys.lastTtftMs]     = firstChunkMs
        ctx.data[ContextKeys.lastTokenCount] = tokenCount
        ctx.data[ContextKeys.lastTotalMs]    = totalMs

        return StepResult(
            stepName:   "send_streaming",
            stepType:   name,
            durationMs: totalMs,
            passed:     !trimmed.isEmpty,
            error:      trimmed.isEmpty ? "Empty streaming response" : nil,
            metadata: [
                "prompt":          prompt,
                "first_chunk_ms":  firstChunkMs,
                "total_ms":        totalMs,
                "decode_ms":       decodeMs,
                "token_count":     tokenCount,
                "tokens_per_sec":  tokensPerSec,
                "max_jitter_ms":   maxJitterMs
            ]
        )
    }

    private func fail(_ msg: String) -> StepResult {
        StepResult(stepName: "send_streaming", stepType: name,
                   durationMs: 0, passed: false, error: msg, metadata: [:])
    }
}
