import Foundation
import QuartzCore

struct LoadDatasetStep: FlowStep {
    let name = "benchmark.load_dataset"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let t0 = CACurrentMediaTime()

        guard let url = Bundle.main.url(
            forResource: "mmlu_subset",
            withExtension: "json",
            subdirectory: "datasets"
        ) else {
            return StepResult(
                stepName:   "load_dataset",
                stepType:   name,
                durationMs: 0,
                passed:     false,
                error:      "Dataset file 'datasets/mmlu_subset.json' not found in bundle"
            )
        }

        let data: Data
        do {
            data = try Data(contentsOf: url)
        } catch {
            return StepResult(
                stepName:   "load_dataset",
                stepType:   name,
                durationMs: 0,
                passed:     false,
                error:      "Failed to read dataset: \(error.localizedDescription)"
            )
        }

        let entries: [MmluEntry]
        do {
            entries = try JSONDecoder().decode([MmluEntry].self, from: data)
        } catch {
            return StepResult(
                stepName:   "load_dataset",
                stepType:   name,
                durationMs: 0,
                passed:     false,
                error:      "Failed to decode dataset: \(error.localizedDescription)"
            )
        }

        ctx.data[ContextKeys.mmluDataset] = entries
        let durationMs = (CACurrentMediaTime() - t0) * 1_000

        return StepResult(
            stepName:   "load_dataset",
            stepType:   name,
            durationMs: durationMs,
            passed:     true,
            metadata:   ["count": entries.count]
        )
    }
}
