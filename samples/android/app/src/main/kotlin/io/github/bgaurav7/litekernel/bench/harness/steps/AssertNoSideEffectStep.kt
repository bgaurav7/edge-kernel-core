package io.github.bgaurav7.litekernel.bench.harness.steps

import io.github.bgaurav7.litekernel.bench.harness.ContextKeys
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.StepResult

class AssertNoSideEffectStep : FlowStep {

    override val name = "tooluse.assert_no_side_effect"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val sideEffectFlag = ctx.data[ContextKeys.SIDE_EFFECT_FLAG]
        val passed = sideEffectFlag != true

        return StepResult(
            stepName   = "assert_no_side_effect",
            stepType   = name,
            durationMs = 0.0,
            passed     = passed,
            error      = if (!passed) "Side effect flag was set — unexpected mutation detected" else null,
            metadata   = mapOf(
                "side_effect_flag" to (sideEffectFlag?.toString() ?: "not_set")
            )
        )
    }
}
