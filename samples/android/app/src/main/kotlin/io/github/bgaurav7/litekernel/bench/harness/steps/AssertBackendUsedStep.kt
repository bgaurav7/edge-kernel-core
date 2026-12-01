package io.github.bgaurav7.litekernel.bench.harness.steps

import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.StepResult

class AssertBackendUsedStep : FlowStep {

    override val name = "backend.assert_backend_used"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val expected = (params["backend"] as? String)
            ?: return StepResult(
                stepName = "assert_backend_used", stepType = name,
                durationMs = 0.0, passed = false,
                error = "Missing required param: backend"
            )
        val actual = ctx.config.backend
        val passed = actual.equals(expected, ignoreCase = true)
        return StepResult(
            stepName   = "assert_backend_used",
            stepType   = name,
            durationMs = 0.0,
            passed     = passed,
            error      = if (!passed) "Expected backend '$expected' but config has '$actual'" else null,
            metadata   = mapOf("expected" to expected, "actual" to actual)
        )
    }
}
