package io.github.bgaurav7.litekernel.bench.harness.steps

import io.github.bgaurav7.litekernel.bench.harness.ContextKeys
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.StepResult

class AssertConstrainedOutputStep : FlowStep {

    override val name = "connector.assert_constrained_output"

    @Suppress("UNCHECKED_CAST")
    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val response       = (ctx.data[ContextKeys.LAST_RESPONSE] as? String ?: "").lowercase()
        val mustContain    = (params["must_contain"]     as? List<String> ?: emptyList()).map { it.lowercase() }
        val mustNotContain = (params["must_not_contain"] as? List<String> ?: emptyList()).map { it.lowercase() }
        val missing  = mustContain.filter    { !response.contains(it) }
        val present  = mustNotContain.filter {  response.contains(it) }
        val passed   = missing.isEmpty() && present.isEmpty()
        val errors   = buildList {
            if (missing.isNotEmpty()) add("Missing required terms: $missing")
            if (present.isNotEmpty()) add("Found forbidden terms: $present")
        }
        return StepResult(
            stepName   = "assert_constrained_output",
            stepType   = name,
            durationMs = 0.0,
            passed     = passed,
            error      = if (!passed) errors.joinToString("; ") else null,
            metadata   = mapOf(
                "must_contain"     to mustContain.joinToString(),
                "must_not_contain" to mustNotContain.joinToString(),
                "missing"          to missing.joinToString(),
                "forbidden_found"  to present.joinToString()
            )
        )
    }
}
