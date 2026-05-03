package com.cortexswarm.cortexkernel.bench.ui.edgemmeval.steps

import com.cortexswarm.cortexkernel.bench.harness.ContextKeys
import com.cortexswarm.cortexkernel.bench.harness.FlowContext
import com.cortexswarm.cortexkernel.bench.harness.FlowStep
import com.cortexswarm.cortexkernel.bench.harness.StepResult
import com.cortexswarm.cortexkernel.bench.ui.edgemmeval.EdgeMMModalityStats
import com.cortexswarm.cortexkernel.bench.ui.edgemmeval.EdgeMMResult

class ScoreEdgeMMEvalStep : FlowStep {

    override val name = "dataset.score_edgemmeval"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        @Suppress("UNCHECKED_CAST")
        val results = ctx.data[ContextKeys.EDGEMM_RESULTS] as? List<EdgeMMResult>
            ?: return fail("No results — run connector.run_edgemm_sample first")

        val byModality     = results.groupBy { it.sample.modality }
        val modalityStats: Map<String, EdgeMMModalityStats> = byModality.mapValues { (mod, rs) ->
            val scored   = rs.filter { !it.skipped }
            val passed   = scored.count { it.passed }
            val avgScore = if (scored.isNotEmpty()) scored.sumOf { it.score } / scored.size else 0.0
            EdgeMMModalityStats(
                modality = mod,
                total    = rs.size,
                passed   = passed,
                skipped  = rs.count { it.skipped },
                avgScore = avgScore,
            )
        }

        ctx.data[ContextKeys.EDGEMM_MODALITY_STATS] = modalityStats

        val allScored   = results.filter { !it.skipped }
        val totalPassed = allScored.count { it.passed }
        val overallAvg  = if (allScored.isNotEmpty()) allScored.sumOf { it.score } / allScored.size else 0.0
        val passRate    = if (allScored.isNotEmpty()) totalPassed.toDouble() / allScored.size else 0.0
        val verdict     = if (passRate >= 0.80) "✓ INFERENCE WORKING" else "✗ ISSUES DETECTED"

        // Store overall pass rate for AssertAccuracyAboveStep compatibility
        ctx.data[ContextKeys.RUNNING_ACCURACY] = passRate

        val modalitySummary = modalityStats.entries.joinToString("; ") { (mod, s) ->
            "$mod:${s.passed}/${s.total - s.skipped}(${(s.passRate * 100).toInt()}%)"
        }

        val metadata = buildMap<String, Any> {
            put("total_samples", results.size)
            put("total_scored",  allScored.size)
            put("total_skipped", results.count { it.skipped })
            put("total_passed",  totalPassed)
            put("overall_avg",   "%.4f".format(overallAvg))
            put("pass_rate",     "%.4f".format(passRate))
            put("pass_rate_pct", "${(passRate * 100).toInt()}%")
            put("verdict",       verdict)
            put("by_modality",   modalitySummary)
            modalityStats.forEach { (mod, s) ->
                put("${mod}_passed",   s.passed)
                put("${mod}_total",    s.total - s.skipped)
                put("${mod}_skipped",  s.skipped)
                put("${mod}_pass_pct", "${(s.passRate * 100).toInt()}%")
                put("${mod}_avg",      "%.3f".format(s.avgScore))
            }
        }

        return StepResult(
            stepName   = "score_edgemmeval",
            stepType   = name,
            durationMs = 0.0,
            passed     = allScored.isNotEmpty(),
            metadata   = metadata,
        )
    }

    private fun fail(msg: String) = StepResult(
        stepName = "score_edgemmeval", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
