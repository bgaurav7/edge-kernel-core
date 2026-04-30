// BenchRunner.swift — timing loop. Zero allocation in hot path.

import QuartzCore

struct BenchRunner {

    func run(flow: Flow, ctx: FlowContext) async -> BenchReport {
        guard let cfg = flow.repeat, let stepType = flow.step else {
            fatalError("BenchRunner requires repeat config and step type")
        }

        guard let step = await FlowRegistry.shared.get(stepType) else {
            fatalError("BenchRunner: unregistered step type '\(stepType)' — add it in the owning BaseTest.registerSteps()")
        }

        let params  = flow.paramsMap
        let startMs = Date().timeIntervalSince1970 * 1_000

        // Pre-allocate — no array growth in hot path
        var timingsMs = [Double](repeating: 0, count: cfg.iterations)

        // Warmup — discard results
        for _ in 0..<cfg.warmup {
            _ = await step.run(ctx: ctx, params: params)
        }

        // Measured iterations
        for i in 0..<cfg.iterations {
            // ── HOT PATH ─────────────────────────────────────────────────
            let t0 = CACurrentMediaTime()
            _ = await step.run(ctx: ctx, params: params)
            timingsMs[i] = (CACurrentMediaTime() - t0) * 1_000
            // ── END HOT PATH ─────────────────────────────────────────────
        }

        return BenchReport(
            flowName:   flow.flow,
            stepType:   stepType,
            tag:        flow.tag,
            iterations: cfg.iterations,
            warmup:     cfg.warmup,
            timingsMs:  timingsMs,
            startMs:    startMs,
            stopMs:     Date().timeIntervalSince1970 * 1_000
        )
    }
}
