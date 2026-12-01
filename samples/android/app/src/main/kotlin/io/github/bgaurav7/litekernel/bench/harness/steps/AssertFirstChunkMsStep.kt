package io.github.bgaurav7.litekernel.bench.harness.steps

import io.github.bgaurav7.litekernel.bench.harness.ContextKeys
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.StepResult

class AssertFirstChunkMsStep : FlowStep {

    override val name = "connector.assert_first_chunk_ms"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val firstChunkMs = ctx.data[ContextKeys.STREAMING_FIRST_CHUNK_MS] as? Double ?: -1.0
        val maxMs        = (params["max_ms"] as? Number)?.toDouble() ?: 5000.0
        val passed       = firstChunkMs in 0.0..maxMs
        return StepResult(
            stepName   = "assert_first_chunk_ms",
            stepType   = name,
            durationMs = 0.0,
            passed     = passed,
            error      = if (!passed)
                "first_chunk_ms=$firstChunkMs exceeds max_ms=$maxMs"
            else null,
            metadata   = mapOf(
                "first_chunk_ms"  to firstChunkMs,
                "max_allowed_ms"  to maxMs
            )
        )
    }
}
