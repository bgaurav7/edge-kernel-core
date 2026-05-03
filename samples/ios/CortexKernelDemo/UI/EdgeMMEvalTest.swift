import SwiftUI

struct EdgeMMEvalTest: BaseTest {
    let id          = "edgemmeval"
    let name        = "EdgeMMEval"
    let description = "200 samples · 7 modalities · accuracy benchmark"
    let tags: [TestTag] = [.auto]

    var options: [TestOption] {[
        TestOption(
            key: "model",
            label: "Model",
            choices: ["litertlm/gemma-4-E2B-it.litertlm"],
            defaultValue: "litertlm/gemma-4-E2B-it.litertlm"
        ),
        TestOption(
            key: "backend",
            label: "Backend",
            choices: ["auto", "cpu", "gpu", "npu"],
            defaultValue: "auto"
        ),
        TestOption(
            key: "modality",
            label: "Modality",
            choices: ["all (200)", "text (39)", "image (34)", "audio (33)", "multiturn (24)",
                      "combination (28)", "structured_output (30)", "tool_call (12)"],
            defaultValue: "all (200)"
        ),
    ]}

    func preflight(
        config: ResolvedConfig,
        onProgress: @Sendable @escaping (PreflightResult) -> Void
    ) async -> PreflightResult {
        onProgress(.checking("Checking model file…"))
        let rel = config.model == "default" ? "litertlm/gemma-4-E2B-it.litertlm" : config.model
        guard ModelPathResolver.exists(rel) else {
            return .error("Model not found: \(ModelPathResolver.resolve(rel))")
        }

        onProgress(.checking("Checking EdgeMMEval dataset…"))
        guard let url = Bundle.main.url(
            forResource: "metadata",
            withExtension: "jsonl",
            subdirectory: "datasets/edgemmeval"
        ) else {
            return .error("Dataset not found: datasets/edgemmeval/metadata.jsonl")
        }

        let content = (try? String(contentsOf: url, encoding: .utf8)) ?? ""
        let lines   = content.components(separatedBy: "\n").filter { !$0.isEmpty }
        if lines.count < 10 {
            return .error(
                "Dataset too small (\(lines.count) entries). Download dataset and rebuild."
            )
        }
        return .ready
    }

    @MainActor
    func manualScreen(config: ResolvedConfig) -> AnyView {
        AnyView(EdgeMMEvalScreen(config: config))
    }

    func flowFiles() -> [String] {
        [
            "edgemmeval_text.json",
            "edgemmeval_image.json",
            "edgemmeval_audio.json",
            "edgemmeval_multiturn.json",
            "edgemmeval_combination.json",
            "edgemmeval_structured_output.json",
            "edgemmeval_tool_call.json",
            "edgemmeval_full.json",
        ]
    }

    func registerSteps() async {
        let r = FlowRegistry.shared
        await r.register("dataset.load_edgemmeval",     LoadEdgeMMEvalStep())
        await r.register("connector.run_edgemm_sample", RunEdgeMMSampleStep())
        await r.register("dataset.score_edgemmeval",    ScoreEdgeMMEvalStep())
    }
}
