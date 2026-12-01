import Foundation
import QuartzCore

struct LoadEdgeMMEvalStep: FlowStep {
    let name = "dataset.load_edgemmeval"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let source     = params["source"]     as? String   ?? "metadata"
        let modalities = params["modalities"] as? [String] ?? []
        let maxSamples = params["max_samples"] as? Int     ?? Int.max

        guard let url = Bundle.main.url(
            forResource:  source,
            withExtension: "jsonl",
            subdirectory: "datasets/edgemmeval"
        ) else {
            return fail(
                "Dataset not found: datasets/edgemmeval/\(source).jsonl"
            )
        }

        let t0 = CACurrentMediaTime()

        guard let content = try? String(contentsOf: url, encoding: .utf8) else {
            return fail("Failed to read \(source).jsonl")
        }

        let decoder = JSONDecoder()
        let entries: [EdgeMMSample] = content
            .components(separatedBy: "\n")
            .filter { !$0.isEmpty }
            .compactMap { line -> EdgeMMSample? in
                guard let data = line.data(using: .utf8) else { return nil }
                return try? decoder.decode(EdgeMMSample.self, from: data)
            }

        let loadMs = (CACurrentMediaTime() - t0) * 1_000

        var dataset = EdgeMMEvalDataset(entries: entries, source: source)
        let errors  = dataset.validate()
        if !errors.isEmpty {
            return fail("Validation: \(errors.prefix(3).joined(separator: "; "))")
        }

        if !modalities.isEmpty { dataset = dataset.filterByModalities(modalities) }
        if maxSamples < dataset.size {
            dataset = EdgeMMEvalDataset(entries: Array(dataset.entries.prefix(maxSamples)), source: source)
        }

        ctx.data[ContextKeys.edgemmDataset]    = dataset
        ctx.data[ContextKeys.edgemmResults]    = [EdgeMMResult]()
        ctx.data[ContextKeys.edgemmCurrentIdx] = 0

        let counts = Dictionary(grouping: dataset.entries, by: { $0.modality })
            .mapValues { $0.count }
            .map { "\($0.key):\($0.value)" }.joined(separator: ", ")

        return StepResult(
            stepName:   "load_edgemmeval",
            stepType:   name,
            durationMs: loadMs,
            passed:     true,
            metadata: [
                "source":          source,
                "entries_loaded":  dataset.size,
                "entries_total":   entries.count,
                "modality_filter": modalities.joined(separator: ", "),
                "load_ms":         loadMs,
                "modality_counts": counts,
            ]
        )
    }

    private func fail(_ msg: String) -> StepResult {
        StepResult(stepName: "load_edgemmeval", stepType: name,
                   durationMs: 0, passed: false, error: msg)
    }
}
