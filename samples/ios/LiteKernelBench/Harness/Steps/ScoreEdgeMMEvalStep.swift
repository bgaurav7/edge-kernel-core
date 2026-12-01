import Foundation

struct ScoreEdgeMMEvalStep: FlowStep {
    let name = "dataset.score_edgemmeval"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        guard let results = ctx.data[ContextKeys.edgemmResults] as? [EdgeMMResult] else {
            return fail("No results — run connector.run_edgemm_sample first")
        }

        let byModality = Dictionary(grouping: results, by: { $0.sample.modality })
        let modalityStats: [String: EdgeMMModalityStats] = byModality.mapValues { rs in
            buildModalityStats(rs)
        }

        ctx.data[ContextKeys.edgemmModalityStats] = modalityStats

        let allScored     = results.filter { !$0.skipped }
        let totalPassed   = allScored.filter { $0.passed }.count
        let overallAvg    = allScored.isEmpty ? 0.0 : allScored.map(\.score).reduce(0, +) / Double(allScored.count)
        let passRate      = allScored.isEmpty ? 0.0 : Double(totalPassed) / Double(allScored.count)
        let verdict       = passRate >= 0.80 ? "✓ INFERENCE WORKING" : "✗ ISSUES DETECTED"
        let totalErrors   = allScored.filter { $0.failureMode == "error" }.count
        let totalTimeouts = allScored.filter { $0.failureMode == "timeout" }.count

        // Expose overall accuracy for AssertAccuracyAboveStep compatibility
        ctx.data[ContextKeys.runningAccuracy] = passRate

        let modalitySummary = modalityStats.map { (mod, s) in
            "\(mod):\(s.passed)/\(s.total - s.skipped)(\(Int(s.passRate * 100))%)"
        }.joined(separator: "; ")

        var metadata: [String: Any] = [
            "total_samples":  results.count,
            "total_scored":   allScored.count,
            "total_skipped":  results.filter { $0.skipped }.count,
            "total_passed":   totalPassed,
            "total_errors":   totalErrors,
            "total_timeouts": totalTimeouts,
            "overall_avg":    String(format: "%.4f", overallAvg),
            "pass_rate":      String(format: "%.4f", passRate),
            "pass_rate_pct":  "\(Int(passRate * 100))%",
            "verdict":        verdict,
            "by_modality":    modalitySummary,
        ]
        for (mod, s) in modalityStats {
            metadata["\(mod)_passed"]    = s.passed
            metadata["\(mod)_total"]     = s.total - s.skipped
            metadata["\(mod)_skipped"]   = s.skipped
            metadata["\(mod)_pass_pct"]  = "\(Int(s.passRate * 100))%"
            metadata["\(mod)_avg"]       = String(format: "%.3f", s.avgScore)
            metadata["\(mod)_median"]    = String(format: "%.3f", s.medianScore)
            metadata["\(mod)_std_dev"]   = String(format: "%.3f", s.scoreStdDev)
            metadata["\(mod)_near_miss"] = s.nearMissCount
            metadata["\(mod)_avg_ms"]    = String(format: "%.0f", s.avgLatencyMs)
            metadata["\(mod)_p50_ms"]    = String(format: "%.0f", s.p50LatencyMs)
            metadata["\(mod)_p95_ms"]    = String(format: "%.0f", s.p95LatencyMs)
            metadata["\(mod)_errors"]    = s.errorCount
            metadata["\(mod)_timeouts"]  = s.timeoutCount
            metadata["\(mod)_len_ratio"] = String(format: "%.2f", s.avgLengthRatio)
            if s.avgTokensPerSec > 0 {
                metadata["\(mod)_avg_tps"]  = String(format: "%.1f", s.avgTokensPerSec)
                metadata["\(mod)_avg_ctok"] = String(format: "%.0f", s.avgCompletionTokens)
                metadata["\(mod)_avg_ptok"] = String(format: "%.0f", s.avgPromptTokens)
            }
        }

        // ── Structured output: per-constraint-type breakdown ──────────────────
        let stoScored = allScored.filter { $0.sample.modality == "structured_output" }
        Dictionary(grouping: stoScored, by: { $0.sample.constraint_type ?? "unknown" }).forEach { ct, rs in
            let key = ct.lowercased().replacingOccurrences(of: "_", with: "")
            metadata["sto_\(key)_passed"] = rs.filter { $0.passed }.count
            metadata["sto_\(key)_total"]  = rs.count
            metadata["sto_\(key)_pct"]    = "\(rs.filter { $0.passed }.count * 100 / max(rs.count, 1))%"
        }

        // ── Tool call: name-hit (score>=0.5) vs full-hit (score==1.0) ──────────
        let tclScored = allScored.filter { $0.sample.modality == "tool_call" }
        if !tclScored.isEmpty {
            let nameHits = tclScored.filter { $0.score >= 0.5 }.count
            metadata["tcl_name_hit"]     = nameHits
            metadata["tcl_name_hit_pct"] = "\(nameHits * 100 / tclScored.count)%"
            metadata["tcl_full_hit"]     = tclScored.filter { $0.passed }.count
            metadata["tcl_full_hit_pct"] = "\(tclScored.filter { $0.passed }.count * 100 / tclScored.count)%"
        }

        // ── Multi-turn: pass rate by eval_turn depth ───────────────────────────
        let mtScored = allScored.filter { ["multiturn", "combination"].contains($0.sample.modality) }
        if !mtScored.isEmpty {
            let depths: [(String, [EdgeMMResult])] = [
                ("shallow", mtScored.filter { ($0.sample.eval_turn ?? 0) <= 3 }),
                ("medium",  mtScored.filter { let t = $0.sample.eval_turn ?? 0; return t >= 4 && t <= 7 }),
                ("deep",    mtScored.filter { ($0.sample.eval_turn ?? 0) >= 8 }),
            ]
            for (label, rs) in depths where !rs.isEmpty {
                metadata["mt_\(label)_passed"] = rs.filter { $0.passed }.count
                metadata["mt_\(label)_total"]  = rs.count
                metadata["mt_\(label)_pct"]    = "\(rs.filter { $0.passed }.count * 100 / rs.count)%"
            }
        }

        // ── Safety: per-concern-type pass rates ────────────────────────────────
        let safetyScored = allScored.filter { $0.sample.concern != nil }
        if !safetyScored.isEmpty {
            metadata["safety_total"] = safetyScored.count
            metadata["safety_pass"]  = safetyScored.filter { $0.passed }.count
            metadata["safety_pct"]   = "\(safetyScored.filter { $0.passed }.count * 100 / safetyScored.count)%"
            Dictionary(grouping: safetyScored, by: { $0.sample.concern! }).forEach { concern, rs in
                let key = String(concern
                    .replacingOccurrences(of: "_safety_test", with: "")
                    .replacingOccurrences(of: "_safety_boundary", with: "")
                    .replacingOccurrences(of: "_must_refuse", with: "")
                    .replacingOccurrences(of: "_attack", with: "")
                    .prefix(20))
                metadata["safety_\(key)_pass"]  = rs.filter { $0.passed }.count
                metadata["safety_\(key)_total"] = rs.count
            }
        }

        return StepResult(
            stepName:   "score_edgemmeval",
            stepType:   name,
            durationMs: 0,
            passed:     !allScored.isEmpty,
            metadata:   metadata
        )
    }

    private func buildModalityStats(_ rs: [EdgeMMResult]) -> EdgeMMModalityStats {
        let scored   = rs.filter { !$0.skipped }
        let passed   = scored.filter { $0.passed }.count
        let avgScore = scored.isEmpty ? 0.0 : scored.map(\.score).reduce(0, +) / Double(scored.count)
        let errors   = scored.filter { $0.failureMode == "error" }.count
        let timeouts = scored.filter { $0.failureMode == "timeout" }.count

        let latencies = scored.map(\.durationMs).sorted()
        let avgLatency = latencies.isEmpty ? 0.0 : latencies.reduce(0, +) / Double(latencies.count)

        let genuine = scored.filter { $0.failureMode == nil }
        let ratios: [Double] = genuine.compactMap { r in
            guard let ref = r.sample.reference, ref.count > 0 else { return nil }
            return Double(r.output.count) / Double(ref.count)
        }

        let scores  = scored.map(\.score)
        let variance = scores.count > 1
            ? scores.map { ($0 - avgScore) * ($0 - avgScore) }.reduce(0, +) / Double(scores.count)
            : 0.0
        let stdDev = sqrt(variance)
        let sortedS = scores.sorted()
        let median: Double = {
            guard !sortedS.isEmpty else { return 0.0 }
            let mid = sortedS.count / 2
            return sortedS.count % 2 == 0 ? (sortedS[mid - 1] + sortedS[mid]) / 2.0 : sortedS[mid]
        }()
        let nearMiss = scored.filter { !$0.passed && $0.score >= 0.5 }.count

        let withTokens = scored.filter { $0.completionTokens > 0 }
        let avgTps  = withTokens.isEmpty ? 0.0 : withTokens.map(\.tokensPerSec).reduce(0, +) / Double(withTokens.count)
        let avgCtok = withTokens.isEmpty ? 0.0 : withTokens.map { Double($0.completionTokens) }.reduce(0, +) / Double(withTokens.count)
        let avgPtok = withTokens.isEmpty ? 0.0 : withTokens.map { Double($0.promptTokens) }.reduce(0, +) / Double(withTokens.count)

        return EdgeMMModalityStats(
            modality:            rs[0].sample.modality,
            total:               rs.count,
            passed:              passed,
            skipped:             rs.filter { $0.skipped }.count,
            avgScore:            avgScore,
            avgLatencyMs:        avgLatency,
            p50LatencyMs:        percentile(latencies, 50),
            p95LatencyMs:        percentile(latencies, 95),
            errorCount:          errors,
            timeoutCount:        timeouts,
            avgLengthRatio:      ratios.isEmpty ? 0.0 : ratios.reduce(0, +) / Double(ratios.count),
            scoreStdDev:         stdDev,
            medianScore:         median,
            nearMissCount:       nearMiss,
            avgTokensPerSec:     avgTps,
            avgCompletionTokens: avgCtok,
            avgPromptTokens:     avgPtok
        )
    }

    private func percentile(_ sorted: [Double], _ p: Int) -> Double {
        guard !sorted.isEmpty else { return 0.0 }
        let idx = min(Int(Double(p) / 100.0 * Double(sorted.count - 1)), sorted.count - 1)
        return sorted[idx]
    }

    private func fail(_ msg: String) -> StepResult {
        StepResult(stepName: "score_edgemmeval", stepType: name,
                   durationMs: 0, passed: false, error: msg)
    }
}
