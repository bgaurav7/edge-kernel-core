package io.github.bgaurav7.litekernel.bench.harness.steps

import io.github.bgaurav7.litekernel.bench.harness.ContextKeys
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.StepResult

class AssertNotEmptyStep : FlowStep {

    override val name = "connector.assert_not_empty"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val response = ctx.data[ContextKeys.LAST_RESPONSE] as? String ?: ""
        val passed   = response.isNotBlank()
        return StepResult(
            stepName   = "assert_not_empty",
            stepType   = name,
            durationMs = 0.0,
            passed     = passed,
            error      = if (!passed) "Expected non-empty response, got blank" else null,
            metadata   = mapOf(
                "response_length" to response.length,
                "ttft_ms"         to (ctx.data[ContextKeys.LAST_TTFT_MS]   as? Double ?: -1.0),
                "total_ms"        to (ctx.data[ContextKeys.LAST_TOTAL_MS]  as? Double ?: -1.0)
            )
        )
    }
}
