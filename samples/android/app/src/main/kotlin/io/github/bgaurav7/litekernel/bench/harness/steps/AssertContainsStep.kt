package io.github.bgaurav7.litekernel.bench.harness.steps

import io.github.bgaurav7.litekernel.bench.harness.ContextKeys
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.StepResult

class AssertContainsStep : FlowStep {

    override val name = "connector.assert_contains"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val response = ctx.data[ContextKeys.LAST_RESPONSE] as? String ?: ""
        val expected = params["expected"] as? String
            ?: return StepResult(
                stepName = "assert_contains", stepType = name,
                durationMs = 0.0, passed = false,
                error = "Missing required param: expected"
            )
        val caseSensitive = params["case_sensitive"] as? Boolean ?: false
        val actual        = if (caseSensitive) response else response.lowercase()
        val needle        = if (caseSensitive) expected else expected.lowercase()
        val passed        = actual.contains(needle)
        val preview       = response.take(200) + if (response.length > 200) "…" else ""
        return StepResult(
            stepName   = "assert_contains",
            stepType   = name,
            durationMs = 0.0,
            passed     = passed,
            error      = if (!passed)
                "Expected response to contain \"$expected\" (case_sensitive=$caseSensitive). Got: \"$preview\""
            else null,
            metadata   = mapOf(
                "expected"        to expected,
                "case_sensitive"  to caseSensitive,
                "response_length" to response.length
            )
        )
    }
}
