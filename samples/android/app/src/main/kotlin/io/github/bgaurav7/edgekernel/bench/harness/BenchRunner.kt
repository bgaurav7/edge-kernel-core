package io.github.bgaurav7.edgekernel.bench.harness

import android.os.SystemClock

class BenchRunner {

    suspend fun run(flow: Flow, ctx: FlowContext): BenchReport {
        val cfg      = requireNotNull(flow.repeat) { "BenchRunner requires repeat config" }
        val stepType = requireNotNull(flow.step)   { "BenchRunner requires step type" }

        val step   = FlowRegistry.get(stepType)
        val params = flow.paramsMap

        val startMs = System.currentTimeMillis().toDouble()

        // Pre-allocate — no array growth in hot path
        val timingsMs = DoubleArray(cfg.iterations)

        // Warmup — discard results
        repeat(cfg.warmup) { step.run(ctx, params) }

        // Measured iterations
        for (i in 0 until cfg.iterations) {
            // ── HOT PATH ─────────────────────────────────────────────────────
            val t0ns = SystemClock.elapsedRealtimeNanos()
            step.run(ctx, params)
            timingsMs[i] = (SystemClock.elapsedRealtimeNanos() - t0ns) / 1_000_000.0
            // ── END HOT PATH ─────────────────────────────────────────────────
        }

        return BenchReport(
            flowName   = flow.flow,
            stepType   = stepType,
            tag        = flow.tag,
            iterations = cfg.iterations,
            warmup     = cfg.warmup,
            timingsMs  = timingsMs.toList(),
            startMs    = startMs,
            stopMs     = System.currentTimeMillis().toDouble()
        )
    }
}
