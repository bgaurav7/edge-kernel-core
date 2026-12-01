package io.github.bgaurav7.litekernel.bench.ui.edgemmeval.steps

import io.github.bgaurav7.litekernel.bench.harness.ContextKeys
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.StepResult
import io.github.bgaurav7.litekernel.bench.ui.edgemmeval.EdgeMMModalityStats
import io.github.bgaurav7.litekernel.bench.ui.edgemmeval.EdgeMMResult
import kotlin.math.pow
import kotlin.math.sqrt

class ScoreEdgeMMEvalStep : FlowStep {

    override val name = "dataset.score_edgemmeval"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        @Suppress("UNCHECKED_CAST")
        val results = ctx.data[ContextKeys.EDGEMM_RESULTS] as? List<EdgeMMResult>
            ?: return fail("No results — run connector.run_edgemm_sample first")

        val byModality     = results.groupBy { it.sample.modality }
        val modalityStats: Map<String, EdgeMMModalityStats> = byModality.mapValues { (mod, rs) ->
            buildModalityStats(mod, rs)
        }

        ctx.data[ContextKeys.EDGEMM_MODALITY_STATS] = modalityStats

        val allScored   = results.filter { !it.skipped }
        val totalPassed = allScored.count { it.passed }
        val overallAvg  = if (allScored.isNotEmpty()) allScored.sumOf { it.score } / allScored.size else 0.0
        val passRate    = if (allScored.isNotEmpty()) totalPassed.toDouble() / allScored.size else 0.0
        val verdict     = if (passRate >= 0.80) "✓ INFERENCE WORKING" else "✗ ISSUES DETECTED"
        val totalErrors   = allScored.count { it.failureMode == "error" }
        val totalTimeouts = allScored.count { it.failureMode == "timeout" }

        // Store overall pass rate for AssertAccuracyAboveStep compatibility
        ctx.data[ContextKeys.RUNNING_ACCURACY] = passRate

        val modalitySummary = modalityStats.entries.joinToString("; ") { (mod, s) ->
            "$mod:${s.passed}/${s.total - s.skipped}(${(s.passRate * 100).toInt()}%)"
        }

        val metadata = mutableMapOf<String, Any>(
            "total_samples"  to results.size,
            "total_scored"   to allScored.size,
            "total_skipped"  to results.count { it.skipped },
            "total_passed"   to totalPassed,
            "total_errors"   to totalErrors,
            "total_timeouts" to totalTimeouts,
            "overall_avg"    to "%.4f".format(overallAvg),
            "pass_rate"      to "%.4f".format(passRate),
            "pass_rate_pct"  to "${(passRate * 100).toInt()}%",
            "verdict"        to verdict,
            "by_modality"    to modalitySummary,
        )
        modalityStats.forEach { (mod, s) ->
            metadata["${mod}_passed"]     = s.passed
            metadata["${mod}_total"]      = s.total - s.skipped
            metadata["${mod}_skipped"]    = s.skipped
            metadata["${mod}_pass_pct"]   = "${(s.passRate * 100).toInt()}%"
            metadata["${mod}_avg"]        = "%.3f".format(s.avgScore)
            metadata["${mod}_median"]     = "%.3f".format(s.medianScore)
            metadata["${mod}_std_dev"]    = "%.3f".format(s.scoreStdDev)
            metadata["${mod}_near_miss"]  = s.nearMissCount
            metadata["${mod}_avg_ms"]     = "%.0f".format(s.avgLatencyMs)
            metadata["${mod}_p50_ms"]     = "%.0f".format(s.p50LatencyMs)
            metadata["${mod}_p95_ms"]     = "%.0f".format(s.p95LatencyMs)
            metadata["${mod}_errors"]     = s.errorCount
            metadata["${mod}_timeouts"]   = s.timeoutCount
            metadata["${mod}_len_ratio"]  = "%.2f".format(s.avgLengthRatio)
            if (s.avgTokensPerSec > 0) {
                metadata["${mod}_avg_tps"]    = "%.1f".format(s.avgTokensPerSec)
                metadata["${mod}_avg_ctok"]   = "%.0f".format(s.avgCompletionTokens)
                metadata["${mod}_avg_ptok"]   = "%.0f".format(s.avgPromptTokens)
            }
        }

        // ── Structured output: per-constraint-type breakdown ──────────────────
        val stoScored = allScored.filter { it.sample.modality == "structured_output" }
        stoScored.groupBy { it.sample.constraint_type ?: "unknown" }.forEach { (ct, rs) ->
            val key = ct.lowercase().replace("_", "")
            metadata["sto_${key}_passed"] = rs.count { it.passed }
            metadata["sto_${key}_total"]  = rs.size
            metadata["sto_${key}_pct"]    = "${rs.count { it.passed } * 100 / rs.size.coerceAtLeast(1)}%"
        }

        // ── Tool call: name-hit (score>=0.5) vs full-hit (score==1.0) ──────────
        val tclScored = allScored.filter { it.sample.modality == "tool_call" }
        if (tclScored.isNotEmpty()) {
            val nameHits = tclScored.count { it.score >= 0.5 }
            metadata["tcl_name_hit"]     = nameHits
            metadata["tcl_name_hit_pct"] = "${nameHits * 100 / tclScored.size}%"
            metadata["tcl_full_hit"]     = tclScored.count { it.passed }
            metadata["tcl_full_hit_pct"] = "${tclScored.count { it.passed } * 100 / tclScored.size}%"
        }

        // ── Multi-turn: pass rate by eval_turn depth ───────────────────────────
        val mtScored = allScored.filter { it.sample.modality in setOf("multiturn", "combination") }
        if (mtScored.isNotEmpty()) {
            mapOf(
                "shallow" to mtScored.filter { (it.sample.eval_turn ?: 0) <= 3 },
                "medium"  to mtScored.filter { (it.sample.eval_turn ?: 0) in 4..7 },
                "deep"    to mtScored.filter { (it.sample.eval_turn ?: 0) >= 8 },
            ).forEach { (label, rs) ->
                if (rs.isNotEmpty()) {
                    metadata["mt_${label}_passed"] = rs.count { it.passed }
                    metadata["mt_${label}_total"]  = rs.size
                    metadata["mt_${label}_pct"]    = "${rs.count { it.passed } * 100 / rs.size}%"
                }
            }
        }

        // ── Safety: per-concern-type pass rates ────────────────────────────────
        val safetyScored = allScored.filter { it.sample.concern != null }
        if (safetyScored.isNotEmpty()) {
            metadata["safety_total"] = safetyScored.size
            metadata["safety_pass"]  = safetyScored.count { it.passed }
            metadata["safety_pct"]   = "${safetyScored.count { it.passed } * 100 / safetyScored.size}%"
            safetyScored.groupBy { it.sample.concern!! }.forEach { (concern, rs) ->
                val key = concern.replace("_safety_test", "").replace("_safety_boundary", "")
                    .replace("_must_refuse", "").replace("_attack", "").take(20)
                metadata["safety_${key}_pass"]  = rs.count { it.passed }
                metadata["safety_${key}_total"] = rs.size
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

    private fun buildModalityStats(modality: String, rs: List<EdgeMMResult>): EdgeMMModalityStats {
        val scored   = rs.filter { !it.skipped }
        val passed   = scored.count { it.passed }
        val avgScore = if (scored.isNotEmpty()) scored.sumOf { it.score } / scored.size else 0.0
        val errors   = scored.count { it.failureMode == "error" }
        val timeouts = scored.count { it.failureMode == "timeout" }

        val latencies = scored.map { it.durationMs }.sorted()
        val avgLatency = if (latencies.isNotEmpty()) latencies.average() else 0.0

        val genuine = scored.filter { it.failureMode == null }
        val ratios  = genuine.mapNotNull { r ->
            val refLen = r.sample.reference?.length?.takeIf { it > 0 } ?: return@mapNotNull null
            r.output.length.toDouble() / refLen
        }

        val scores  = scored.map { it.score }
        val stdDev  = if (scores.size > 1) sqrt(scores.sumOf { (it - avgScore).pow(2) } / scores.size) else 0.0
        val sortedS = scores.sorted()
        val median  = if (sortedS.isEmpty()) 0.0
                      else if (sortedS.size % 2 == 0) (sortedS[sortedS.size / 2 - 1] + sortedS[sortedS.size / 2]) / 2.0
                      else sortedS[sortedS.size / 2]
        val nearMiss = scored.count { !it.passed && it.score >= 0.5 }

        val withTokens = scored.filter { it.completionTokens > 0 }
        val avgTps     = if (withTokens.isNotEmpty()) withTokens.map { it.tokensPerSec }.average() else 0.0
        val avgCtok    = if (withTokens.isNotEmpty()) withTokens.map { it.completionTokens.toDouble() }.average() else 0.0
        val avgPtok    = if (withTokens.isNotEmpty()) withTokens.map { it.promptTokens.toDouble() }.average() else 0.0

        return EdgeMMModalityStats(
            modality             = modality,
            total                = rs.size,
            passed               = passed,
            skipped              = rs.count { it.skipped },
            avgScore             = avgScore,
            avgLatencyMs         = avgLatency,
            p50LatencyMs         = percentile(latencies, 50),
            p95LatencyMs         = percentile(latencies, 95),
            errorCount           = errors,
            timeoutCount         = timeouts,
            avgLengthRatio       = if (ratios.isNotEmpty()) ratios.average() else 0.0,
            scoreStdDev          = stdDev,
            medianScore          = median,
            nearMissCount        = nearMiss,
            avgTokensPerSec      = avgTps,
            avgCompletionTokens  = avgCtok,
            avgPromptTokens      = avgPtok,
        )
    }

    private fun percentile(sorted: List<Double>, p: Int): Double {
        if (sorted.isEmpty()) return 0.0
        val idx = ((p / 100.0) * (sorted.size - 1)).toInt().coerceIn(0, sorted.size - 1)
        return sorted[idx]
    }

    private fun fail(msg: String) = StepResult(
        stepName = "score_edgemmeval", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
