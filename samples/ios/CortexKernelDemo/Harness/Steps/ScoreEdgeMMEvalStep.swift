import Foundation

struct ScoreEdgeMMEvalStep: FlowStep {
    let name = "dataset.score_edgemmeval"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        guard let results = ctx.data[ContextKeys.edgemmResults] as? [EdgeMMResult] else {
            return fail("No results — run connector.run_edgemm_sample first")
        }

        let byModality = Dictionary(grouping: results, by: { $0.sample.modality })
        let modalityStats: [String: EdgeMMModalityStats] = byModality.mapValues { rs in
            let scored   = rs.filter { !$0.skipped }
            let passed   = scored.filter { $0.passed }.count
            let avgScore = scored.isEmpty ? 0.0 : scored.map(\.score).reduce(0, +) / Double(scored.count)
            return EdgeMMModalityStats(
                modality: rs[0].sample.modality,
                total:    rs.count,
                passed:   passed,
                skipped:  rs.filter { $0.skipped }.count,
                avgScore: avgScore
            )
        }

        ctx.data[ContextKeys.edgemmModalityStats] = modalityStats

        let allScored   = results.filter { !$0.skipped }
        let totalPassed = allScored.filter { $0.passed }.count
        let overallAvg  = allScored.isEmpty ? 0.0 : allScored.map(\.score).reduce(0, +) / Double(allScored.count)
        let passRate    = allScored.isEmpty ? 0.0 : Double(totalPassed) / Double(allScored.count)
        let verdict     = passRate >= 0.80 ? "✓ INFERENCE WORKING" : "✗ ISSUES DETECTED"

        // Expose overall accuracy for AssertAccuracyAboveStep compatibility
        ctx.data[ContextKeys.runningAccuracy] = passRate

        let modalitySummary = modalityStats.map { (mod, s) in
            "\(mod):\(s.passed)/\(s.total - s.skipped)(\(Int(s.passRate * 100))%)"
        }.joined(separator: "; ")

        var metadata: [String: Any] = [
            "total_samples": results.count,
            "total_scored":  allScored.count,
            "total_skipped": results.filter { $0.skipped }.count,
            "total_passed":  totalPassed,
            "overall_avg":   String(format: "%.4f", overallAvg),
            "pass_rate":     String(format: "%.4f", passRate),
            "pass_rate_pct": "\(Int(passRate * 100))%",
            "verdict":       verdict,
            "by_modality":   modalitySummary,
        ]
        for (mod, s) in modalityStats {
            metadata["\(mod)_passed"]   = s.passed
            metadata["\(mod)_total"]    = s.total - s.skipped
            metadata["\(mod)_skipped"]  = s.skipped
            metadata["\(mod)_pass_pct"] = "\(Int(s.passRate * 100))%"
            metadata["\(mod)_avg"]      = String(format: "%.3f", s.avgScore)
        }

        return StepResult(
            stepName:   "score_edgemmeval",
            stepType:   name,
            durationMs: 0,
            passed:     !allScored.isEmpty,
            metadata:   metadata
        )
    }

    private func fail(_ msg: String) -> StepResult {
        StepResult(stepName: "score_edgemmeval", stepType: name,
                   durationMs: 0, passed: false, error: msg)
    }
}
