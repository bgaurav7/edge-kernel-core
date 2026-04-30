@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import Darwin
import QuartzCore

struct MeasurePrefillStep: FlowStep {

    let name = "perf.measure_prefill"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let t0 = CACurrentMediaTime()

        guard let key = ctx.data["engine_key"] as? String,
              let engine = EngineHolder.shared.get(key: key) else {
            return fail("No engine loaded — run lifecycle.load_model first")
        }

        let prompt     = params["prompt"] as? String ?? BenchPrompts.long
        let iterations = params["iterations"] as? Int ?? 5
        let warmup     = params["warmup"]     as? Int ?? 1
        let maxTokens  = params["max_tokens"] as? Int ?? 512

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

        let acc = BenchAccumulator(iterations: iterations, warmup: warmup)

        // Warmup
        for _ in 0 ..< warmup {
            let snapshot: [ChatMessage] = [
                ChatMessage(role: .user, parts: [userPart], toolResults: [], metadata: [:])
            ]
            _ = try? await runStreamingAsync(engine: engine, history: snapshot, settings: exec) { _ in }
        }

        // Measured runs
        for _ in 0 ..< iterations {
            let snapshot: [ChatMessage] = [
                ChatMessage(role: .user, parts: [userPart], toolResults: [], metadata: [:])
            ]
            var firstChunkMs = -1.0
            var tokenCount   = 0
            let memBefore    = physicalMemoryMb()
            let iterT0       = CACurrentMediaTime()

            _ = try? await runStreamingAsync(engine: engine, history: snapshot, settings: exec) { _ in
                let nowMs = (CACurrentMediaTime() - iterT0) * 1_000
                if firstChunkMs < 0 { firstChunkMs = nowMs }
                tokenCount += 1
            }

            let totalMs  = (CACurrentMediaTime() - iterT0) * 1_000
            let memAfter = physicalMemoryMb()
            let ttft     = firstChunkMs >= 0 ? firstChunkMs : totalMs

            acc.record(ttft: ttft, total: totalMs, tokens: tokenCount, memDelta: max(0, memAfter - memBefore))
        }

        ctx.data[ContextKeys.benchAccumulator]      = acc
        ctx.data[ContextKeys.benchPrefillMs]        = acc.ttftStats().median
        ctx.data[ContextKeys.benchPrefillMsPerToken] = promptTokens > 0
            ? acc.ttftStats().median / Double(promptTokens)
            : 0

        let durationMs = (CACurrentMediaTime() - t0) * 1_000
        return StepResult(
            stepName:   "measure_prefill",
            stepType:   name,
            durationMs: durationMs,
            passed:     true,
            metadata: [
                "iterations":             iterations,
                "warmup":                 warmup,
                "prompt_tokens":          promptTokens,
                "prefill_ms_median":      acc.ttftStats().median,
                "prefill_ms_per_token":   ctx.data[ContextKeys.benchPrefillMsPerToken] as? Double ?? 0
            ]
        )
    }

    private func fail(_ msg: String) -> StepResult {
        StepResult(stepName: "measure_prefill", stepType: name,
                   durationMs: 0, passed: false, error: msg, metadata: [:])
    }

    private func physicalMemoryMb() -> Double {
        var info  = task_vm_info_data_t()
        var count = mach_msg_type_number_t(
            MemoryLayout<task_vm_info_data_t>.size / MemoryLayout<integer_t>.size
        )
        let kr = withUnsafeMutablePointer(to: &info) {
            $0.withMemoryRebound(to: integer_t.self, capacity: Int(count)) {
                task_info(mach_task_self_, task_flavor_t(TASK_VM_INFO), $0, &count)
            }
        }
        return kr == KERN_SUCCESS ? Double(info.phys_footprint) / 1_048_576 : 0
    }
}
