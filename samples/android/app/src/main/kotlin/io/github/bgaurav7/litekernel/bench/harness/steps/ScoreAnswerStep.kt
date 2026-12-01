package io.github.bgaurav7.litekernel.bench.harness.steps

import io.github.bgaurav7.litekernel.bench.harness.ContextKeys
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.StepResult
import io.github.bgaurav7.litekernel.bench.harness.mmlu.QuestionResult

class ScoreAnswerStep : FlowStep {

    override val name = "benchmark.score_accuracy"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        @Suppress("UNCHECKED_CAST")
        val results = ctx.data[ContextKeys.QUESTION_RESULTS] as? List<QuestionResult>
            ?: return fail("No question results — run benchmark.answer_mcq first")

        val total   = results.size
        val correct = results.count { it.correct }
        val accuracy = if (total > 0) correct.toDouble() / total.toDouble() else 0.0

        ctx.data[ContextKeys.CORRECT_COUNT]    = correct
        ctx.data[ContextKeys.TOTAL_COUNT]      = total
        ctx.data[ContextKeys.RUNNING_ACCURACY] = accuracy

        return StepResult(
            stepName   = "score_accuracy",
            stepType   = name,
            durationMs = 0.0,
            passed     = true,
            metadata   = mapOf(
                "total"    to total,
                "correct"  to correct,
                "accuracy" to accuracy
            )
        )
    }

    private fun fail(msg: String) = StepResult(
        stepName = "score_accuracy", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
