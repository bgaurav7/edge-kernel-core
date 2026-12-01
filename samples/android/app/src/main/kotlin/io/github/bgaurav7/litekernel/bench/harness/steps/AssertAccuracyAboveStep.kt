package io.github.bgaurav7.litekernel.bench.harness.steps

import io.github.bgaurav7.litekernel.bench.harness.ContextKeys
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.StepResult

class AssertAccuracyAboveStep : FlowStep {

    override val name = "benchmark.assert_accuracy_above"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val threshold: Double = when (val raw = params["min"]) {
            is Double -> raw
            is Float  -> raw.toDouble()
            is Int    -> raw.toDouble()
            is String -> raw.toDoubleOrNull()
                ?: return fail("Could not parse 'min' as a number: $raw")
            else      -> return fail("Missing required param: min")
        }

        val accuracy = ctx.data[ContextKeys.RUNNING_ACCURACY] as? Double
            ?: return fail("No accuracy score found — run benchmark.score_accuracy first")

        val passed = accuracy >= threshold
        val pct    = "%.1f".format(accuracy * 100)
        val thrPct = "%.1f".format(threshold * 100)

        return StepResult(
            stepName   = "assert_accuracy_above",
            stepType   = name,
            durationMs = 0.0,
            passed     = passed,
            error      = if (!passed) "Accuracy $pct% is below threshold $thrPct%" else null,
            metadata   = mapOf(
                "accuracy"  to accuracy,
                "threshold" to threshold,
                "passed"    to passed
            )
        )
    }

    private fun fail(msg: String) = StepResult(
        stepName = "assert_accuracy_above", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
