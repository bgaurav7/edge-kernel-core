@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import Foundation
import QuartzCore

struct AnswerMcqStep: FlowStep {
    let name = "benchmark.answer_mcq"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let t0 = CACurrentMediaTime()

        guard let key = ctx.data["engine_key"] as? String,
              let engine = EngineHolder.shared.get(key: key) else {
            return StepResult(
                stepName:   "answer_mcq",
                stepType:   name,
                durationMs: 0,
                passed:     false,
                error:      "No engine loaded — run lifecycle.load_model first"
            )
        }

        guard let dataset = ctx.data[ContextKeys.mmluDataset] as? [MmluEntry] else {
            return StepResult(
                stepName:   "answer_mcq",
                stepType:   name,
                durationMs: 0,
                passed:     false,
                error:      "No dataset found — run benchmark.load_dataset first"
            )
        }

        let exec = ExecutionSettings(
            temperature:         0.0,
            maxTokens:           32,
            topP:                1.0,
            stopSequences:       [],
            candidateCount:      1,
            tools:               [],
            toolChoice:          nil,
            constrainedDecoding: nil
        )

        var results: [QuestionResult] = []

        for entry in dataset {
            let prompt = McqPromptBuilder.build(entry)
            let userPart = ContentPart(type: .text, text: prompt, metadata: [:])
            let history: [ChatMessage] = [
                ChatMessage(role: .user, parts: [userPart], toolResults: [], metadata: [:])
            ]

            let result = engine.runCompletion(history: history, settings: exec)
            let predicted = AnswerParser.parse(result.text.trimmingCharacters(in: .whitespacesAndNewlines))
            let correct = predicted == entry.answer.uppercased()

            results.append(QuestionResult(
                id:        entry.id,
                question:  entry.question,
                expected:  entry.answer.uppercased(),
                predicted: predicted,
                correct:   correct
            ))
        }

        ctx.data[ContextKeys.questionResults] = results
        let durationMs = (CACurrentMediaTime() - t0) * 1_000

        return StepResult(
            stepName:   "answer_mcq",
            stepType:   name,
            durationMs: durationMs,
            passed:     true,
            metadata:   ["questions_answered": results.count]
        )
    }
}
