package io.github.bgaurav7.edgekernel.bench.ui.edgemmeval.steps

import io.github.bgaurav7.edgekernel.bench.harness.AppContextHolder
import io.github.bgaurav7.edgekernel.bench.harness.ContextKeys
import io.github.bgaurav7.edgekernel.bench.harness.FlowContext
import io.github.bgaurav7.edgekernel.bench.harness.FlowStep
import io.github.bgaurav7.edgekernel.bench.harness.StepResult
import io.github.bgaurav7.edgekernel.bench.ui.edgemmeval.EdgeMMEvalDataset
import io.github.bgaurav7.edgekernel.bench.ui.edgemmeval.EdgeMMResult
import io.github.bgaurav7.edgekernel.bench.ui.edgemmeval.EdgeMMSample
import kotlinx.serialization.json.Json

class LoadEdgeMMEvalStep : FlowStep {

    override val name = "dataset.load_edgemmeval"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val source     = params["source"]     as? String   ?: "metadata"
        @Suppress("UNCHECKED_CAST")
        val modalities = (params["modalities"] as? List<String>) ?: emptyList()
        val maxSamples = (params["max_samples"] as? Number)?.toInt() ?: Int.MAX_VALUE

        val rawJson = try {
            AppContextHolder.app.assets
                .open("datasets/edgemmeval/$source.jsonl")
                .bufferedReader().readText()
        } catch (e: Exception) {
            return fail("Dataset not found: datasets/edgemmeval/$source.jsonl")
        }

        val t0      = System.currentTimeMillis()
        val jsonFmt = Json { ignoreUnknownKeys = true }
        val entries: List<EdgeMMSample> = try {
            rawJson.lines()
                .filter { it.isNotBlank() }
                .map { jsonFmt.decodeFromString<EdgeMMSample>(it) }
        } catch (e: Exception) {
            return fail("Failed to parse $source.jsonl: ${e.message}")
        }
        val loadMs = (System.currentTimeMillis() - t0).toDouble()

        var dataset = EdgeMMEvalDataset(entries = entries, source = source)
        val errors  = dataset.validate()
        if (errors.isNotEmpty()) {
            return fail("Dataset validation: ${errors.take(3).joinToString("; ")}")
        }

        if (modalities.isNotEmpty()) dataset = dataset.filterByModalities(modalities)
        if (maxSamples < dataset.size) {
            dataset = EdgeMMEvalDataset(entries = dataset.entries.take(maxSamples), source = source)
        }

        ctx.data[ContextKeys.EDGEMM_DATASET]     = dataset
        ctx.data[ContextKeys.EDGEMM_RESULTS]     = mutableListOf<EdgeMMResult>()
        ctx.data[ContextKeys.EDGEMM_CURRENT_IDX] = 0

        val modalityCounts = dataset.entries
            .groupBy { it.modality }
            .mapValues { it.value.size }

        return StepResult(
            stepName   = "load_edgemmeval",
            stepType   = name,
            durationMs = loadMs,
            passed     = true,
            metadata   = mapOf(
                "source"          to source,
                "entries_loaded"  to dataset.size,
                "entries_total"   to entries.size,
                "modality_filter" to modalities.joinToString(),
                "load_ms"         to loadMs,
                "modality_counts" to modalityCounts.entries.joinToString { "${it.key}:${it.value}" }
            )
        )
    }

    private fun fail(msg: String) = StepResult(
        stepName = "load_edgemmeval", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
