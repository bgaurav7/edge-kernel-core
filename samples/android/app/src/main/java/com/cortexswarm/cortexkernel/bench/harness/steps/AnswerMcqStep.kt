package com.cortexswarm.cortexkernel.bench.harness.steps

import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatMessage
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatRole
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPart
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPartType
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ExecutionSettings
import com.cortexswarm.cortexkernel.bench.harness.ContextKeys
import com.cortexswarm.cortexkernel.bench.harness.EngineHolder
import com.cortexswarm.cortexkernel.bench.harness.FlowContext
import com.cortexswarm.cortexkernel.bench.harness.FlowStep
import com.cortexswarm.cortexkernel.bench.harness.StepResult
import com.cortexswarm.cortexkernel.bench.harness.mmlu.AnswerParser
import com.cortexswarm.cortexkernel.bench.harness.mmlu.McqPromptBuilder
import com.cortexswarm.cortexkernel.bench.harness.mmlu.MmluEntry
import com.cortexswarm.cortexkernel.bench.harness.mmlu.QuestionResult
import kotlinx.coroutines.withTimeoutOrNull

class AnswerMcqStep : FlowStep {

    override val name = "benchmark.answer_mcq"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val key = ctx.data[ContextKeys.ENGINE_KEY] as? String
            ?: return fail("No engine loaded — run lifecycle.load_model first")
        val engine = EngineHolder.get(key)
            ?: return fail("Engine '$key' not found in EngineHolder")

        @Suppress("UNCHECKED_CAST")
        val dataset = ctx.data[ContextKeys.MMLU_DATASET] as? List<MmluEntry>
            ?: return fail("No dataset loaded — run benchmark.load_dataset first")

        val exec          = ExecutionSettings(0.0f, 32, 1.0f, emptyList(), 1, emptyList())
        val results       = ArrayList<QuestionResult>(dataset.size)
        var timedOutCount = 0

        for (entry in dataset) {
            val prompt   = McqPromptBuilder.build(entry)
            val userPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = prompt }
            val history  = listOf(ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap()))

            val completionResult = withTimeoutOrNull(30_000L) {
                engine.runCompletion(history, exec)
            }

            val predicted: String
            if (completionResult == null) {
                predicted = ""
                timedOutCount++
            } else {
                predicted = AnswerParser.parse(completionResult.text.trim())
            }

            results.add(
                QuestionResult(
                    id        = entry.id,
                    question  = entry.question,
                    expected  = entry.answer,
                    predicted = predicted,
                    correct   = completionResult != null && predicted == entry.answer
                )
            )
        }

        val correct = results.count { it.correct }
        ctx.data[ContextKeys.QUESTION_RESULTS] = results

        return StepResult(
            stepName   = "answer_mcq",
            stepType   = name,
            durationMs = 0.0,
            passed     = true,
            metadata   = mapOf(
                "total"     to results.size,
                "correct"   to correct,
                "timed_out" to timedOutCount
            )
        )
    }

    private fun fail(msg: String) = StepResult(
        stepName = "answer_mcq", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
