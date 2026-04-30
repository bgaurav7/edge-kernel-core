@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import Foundation
import QuartzCore

private let kQuestionTimeoutNs: UInt64 = 30_000_000_000  // 30 s

struct AnswerMcqStep: FlowStep {
    let name = "benchmark.answer_mcq"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let t0 = CACurrentMediaTime()

        guard let key = ctx.data[ContextKeys.engineKey] as? String,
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
        var timedOut = 0

        for entry in dataset {
            let prompt = McqPromptBuilder.build(entry)

            // runCompletion is synchronous — race it against a 30 s timeout task.
            // history is built inside the task so it's not in the calling region (Swift 6 SE-0414).
            let resultText: String? = await withTaskGroup(of: String?.self) { group in
                group.addTask {
                    let part = ContentPart(type: .text, text: prompt, metadata: [:])
                    let hist: [ChatMessage] = [
                        ChatMessage(role: .user, parts: [part], toolResults: [], metadata: [:])
                    ]
                    return engine.runCompletion(history: hist, settings: exec).text
                }
                group.addTask {
                    try? await Task.sleep(nanoseconds: kQuestionTimeoutNs)
                    return nil
                }
                let first = await group.next()!
                group.cancelAll()
                return first
            }

            let predicted: String
            if let text = resultText {
                predicted = AnswerParser.parse(text.trimmingCharacters(in: .whitespacesAndNewlines))
            } else {
                predicted = ""
                timedOut += 1
            }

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
            metadata:   [
                "questions_answered": results.count,
                "timed_out":          timedOut
            ]
        )
    }
}
