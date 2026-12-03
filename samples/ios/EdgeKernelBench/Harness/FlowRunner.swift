// FlowRunner.swift — executes a step-chain flow (Shape A). Timing discipline enforced.

import QuartzCore

final class FlowRunner: @unchecked Sendable {

    private var statusContinuation: AsyncStream<StepResult>.Continuation?
    private(set) var statusStream: AsyncStream<StepResult>

    init() {
        var cont: AsyncStream<StepResult>.Continuation?
        statusStream = AsyncStream { cont = $0 }
        statusContinuation = cont
    }

    func run(flow: Flow, ctx: FlowContext) async -> FlowReport {
        guard let stepDefs = flow.steps, !stepDefs.isEmpty else {
            fatalError("FlowRunner.run() requires a step-chain flow (steps must be non-empty)")
        }

        let startMs = Date().timeIntervalSince1970 * 1_000
        var results = [StepResult]()
        results.reserveCapacity(stepDefs.count)

        for stepDef in stepDefs {
            let shortName = stepDef.step.components(separatedBy: ".").last ?? stepDef.step

            guard let step = await FlowRegistry.shared.get(stepDef.step) else {
                let result = StepResult(
                    stepName:   shortName,
                    stepType:   stepDef.step,
                    durationMs: 0,
                    passed:     false,
                    error:      "Unregistered step type '\(stepDef.step)' — add it in \(type(of: self)).registerSteps()"
                )
                results.append(result)
                statusContinuation?.yield(result)
                break
            }

            let params = stepDef.paramsMap

            // ── HOT PATH ─────────────────────────────────────────────────
            let t0     = CACurrentMediaTime()
            let output = await step.run(ctx: ctx, params: params)
            let t1     = CACurrentMediaTime()
            // ── END HOT PATH ─────────────────────────────────────────────

            let result = StepResult(
                stepName:   shortName,
                stepType:   stepDef.step,
                durationMs: (t1 - t0) * 1_000,
                passed:     output.passed,
                error:      output.error,
                metadata:   output.metadata
            )
            results.append(result)

            statusContinuation?.yield(result)
            if !result.passed { break }
        }

        return FlowReport(
            flowName: flow.flow,
            tag:      flow.tag,
            results:  results,
            startMs:  startMs,
            stopMs:   Date().timeIntervalSince1970 * 1_000
        )
    }
}
