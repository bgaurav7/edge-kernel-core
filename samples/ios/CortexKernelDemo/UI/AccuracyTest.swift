import SwiftUI

struct AccuracyTest: BaseTest {
    let id          = "accuracy"
    let name        = "Accuracy Benchmark"
    let description = "MMLU 100-question MCQ accuracy evaluation"
    let tags: [TestTag] = [.bench]

    var options: [TestOption] {[
        TestOption(
            key: "model",
            label: "Model",
            choices: ["litertlm/gemma-4-E2B-it.litertlm"],
            defaultValue: "litertlm/gemma-4-E2B-it.litertlm"
        )
    ]}

    func preflight(
        config: ResolvedConfig,
        onProgress: @Sendable @escaping (PreflightResult) -> Void
    ) async -> PreflightResult {
        onProgress(.checking("Checking model file…"))
        let rel = config.model == "default" ? "litertlm/gemma-4-E2B-it.litertlm" : config.model
        return ModelPathResolver.exists(rel)
            ? .ready
            : .error("Model not found: \(ModelPathResolver.resolve(rel))")
    }

    @MainActor
    func manualScreen(config: ResolvedConfig) -> AnyView {
        AnyView(AccuracyScreen(config: config))
    }

    func flowFiles() -> [String] { ["accuracy_mmlu.json"] }
}
