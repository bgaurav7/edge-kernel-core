package io.github.bgaurav7.edgekernel.bench.harness.steps

import io.github.bgaurav7.edgekernel.bench.harness.ContextKeys
import io.github.bgaurav7.edgekernel.bench.harness.FlowContext
import io.github.bgaurav7.edgekernel.bench.harness.FlowStep
import io.github.bgaurav7.edgekernel.bench.harness.StepResult

class AssertContextReferenceStep : FlowStep {

    override val name = "connector.assert_context_reference"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val response = (ctx.data[ContextKeys.LAST_RESPONSE] as? String ?: "").lowercase()
        @Suppress("UNCHECKED_CAST")
        val keywords = (params["keywords"] as? List<String>)?.map { it.lowercase() }
            ?: return StepResult(
                stepName = "assert_context_reference", stepType = name,
                durationMs = 0.0, passed = false,
                error = "Missing required param: keywords (List<String>)"
            )
        val matched = keywords.filter { response.contains(it) }
        val passed  = matched.isNotEmpty()
        return StepResult(
            stepName   = "assert_context_reference",
            stepType   = name,
            durationMs = 0.0,
            passed     = passed,
            error      = if (!passed) "Response did not reference any of: $keywords" else null,
            metadata   = mapOf(
                "keywords"        to keywords.joinToString(),
                "matched"         to matched.joinToString(),
                "response_length" to response.length
            )
        )
    }
}
