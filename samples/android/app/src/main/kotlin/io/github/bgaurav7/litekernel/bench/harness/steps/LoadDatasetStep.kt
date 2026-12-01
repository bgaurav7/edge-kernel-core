package io.github.bgaurav7.litekernel.bench.harness.steps

import io.github.bgaurav7.litekernel.bench.harness.AppContextHolder
import io.github.bgaurav7.litekernel.bench.harness.ContextKeys
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.StepResult
import io.github.bgaurav7.litekernel.bench.harness.mmlu.MmluEntry
import org.json.JSONArray

class LoadDatasetStep : FlowStep {

    override val name = "benchmark.load_dataset"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val file = params["file"] as? String
            ?: return fail("Missing required param: file")

        val json = AppContextHolder.app.assets.open("datasets/$file").use { stream ->
            stream.bufferedReader().readText()
        }

        val array = JSONArray(json)
        val entries = ArrayList<MmluEntry>(array.length())

        for (i in 0 until array.length()) {
            val obj = array.getJSONObject(i)
            val choicesArr = obj.getJSONArray("choices")
            val choices = ArrayList<String>(choicesArr.length())
            for (j in 0 until choicesArr.length()) {
                choices.add(choicesArr.getString(j))
            }
            entries.add(
                MmluEntry(
                    id       = obj.getString("id"),
                    subject  = obj.getString("subject"),
                    question = obj.getString("question"),
                    choices  = choices,
                    answer   = obj.getString("answer")
                )
            )
        }

        ctx.data[ContextKeys.MMLU_DATASET] = entries

        return StepResult(
            stepName   = "load_dataset",
            stepType   = name,
            durationMs = 0.0,
            passed     = true,
            metadata   = mapOf("count" to entries.size, "file" to file)
        )
    }

    private fun fail(msg: String) = StepResult(
        stepName = "load_dataset", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
