import Foundation
import QuartzCore

struct AssertAccuracyAboveStep: FlowStep {
    let name = "benchmark.assert_accuracy_above"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let t0 = CACurrentMediaTime()

        let threshold: Double
        if let v = params["min"] as? Double {
            threshold = v
        } else if let v = params["min"] as? Float {
            threshold = Double(v)
        } else if let v = params["min"] as? Int {
            threshold = Double(v)
        } else if let v = params["min"] as? String, let parsed = Double(v) {
            threshold = parsed
        } else {
            return StepResult(
                stepName:   "assert_accuracy_above",
                stepType:   name,
                durationMs: 0,
                passed:     false,
                error:      "Missing or invalid 'min' param (expected a number)"
            )
        }

        guard let accuracy = ctx.data[ContextKeys.runningAccuracy] as? Double else {
            return StepResult(
                stepName:   "assert_accuracy_above",
                stepType:   name,
                durationMs: 0,
                passed:     false,
                error:      "No running accuracy found — run benchmark.score_accuracy first"
            )
        }

        let passed = accuracy >= threshold
        let durationMs = (CACurrentMediaTime() - t0) * 1_000

        return StepResult(
            stepName:   "assert_accuracy_above",
            stepType:   name,
            durationMs: durationMs,
            passed:     passed,
            error:      passed ? nil :
                "Accuracy \(String(format: "%.2f%%", accuracy * 100)) is below threshold \(String(format: "%.2f%%", threshold * 100))",
            metadata:   [
                "accuracy":  String(format: "%.4f", accuracy),
                "threshold": String(format: "%.4f", threshold)
            ]
        )
    }
}
