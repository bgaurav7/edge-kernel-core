import Foundation
import QuartzCore

struct ScoreAnswerStep: FlowStep {
    let name = "benchmark.score_accuracy"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let t0 = CACurrentMediaTime()

        guard let results = ctx.data[ContextKeys.questionResults] as? [QuestionResult] else {
            return StepResult(
                stepName:   "score_accuracy",
                stepType:   name,
                durationMs: 0,
                passed:     false,
                error:      "No question results found — run benchmark.answer_mcq first"
            )
        }

        let total   = results.count
        let correct = results.filter { $0.correct }.count
        let accuracy = total > 0 ? Double(correct) / Double(total) : 0.0

        ctx.data[ContextKeys.correctCount]     = correct
        ctx.data[ContextKeys.totalCount]       = total
        ctx.data[ContextKeys.runningAccuracy]  = accuracy

        let durationMs = (CACurrentMediaTime() - t0) * 1_000

        return StepResult(
            stepName:   "score_accuracy",
            stepType:   name,
            durationMs: durationMs,
            passed:     true,
            metadata:   [
                "correct":  correct,
                "total":    total,
                "accuracy": String(format: "%.4f", accuracy)
            ]
        )
    }
}
