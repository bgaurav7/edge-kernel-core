@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import QuartzCore

/// Shared warmup + measured streaming loop used by BenchGenerateStep and MeasurePrefillStep.
func runBenchLoop(
    engine:     LiteRtLmChatCompletion,
    userPart:   ContentPart,
    iterations: Int,
    warmup:     Int,
    exec:       ExecutionSettings
) async -> BenchAccumulator {
    let acc = BenchAccumulator(iterations: iterations, warmup: warmup)

    for _ in 0 ..< warmup {
        let snapshot: [ChatMessage] = [
            ChatMessage(role: .user, parts: [userPart], toolResults: [], metadata: [:])
        ]
        _ = try? await runStreamingAsync(engine: engine, history: snapshot, settings: exec) { _ in }
    }

    for _ in 0 ..< iterations {
        let snapshot: [ChatMessage] = [
            ChatMessage(role: .user, parts: [userPart], toolResults: [], metadata: [:])
        ]
        var firstChunkMs = -1.0
        var tokenCount   = 0
        let memBefore    = MemoryMeter.currentMb()
        let iterT0       = CACurrentMediaTime()

        _ = try? await runStreamingAsync(engine: engine, history: snapshot, settings: exec) { _ in
            let nowMs = (CACurrentMediaTime() - iterT0) * 1_000
            if firstChunkMs < 0 { firstChunkMs = nowMs }
            tokenCount += 1
        }

        let totalMs  = (CACurrentMediaTime() - iterT0) * 1_000
        let memAfter = MemoryMeter.currentMb()
        let ttft     = firstChunkMs >= 0 ? firstChunkMs : totalMs

        acc.record(ttft: ttft, total: totalMs, tokens: tokenCount, memDelta: max(0, memAfter - memBefore))
    }

    return acc
}
