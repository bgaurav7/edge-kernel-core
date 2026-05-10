import SwiftUI

struct AccuracyTest: BaseTest {
    let id          = "accuracy"
    let name        = "Accuracy Benchmark"
    let description = "MMLU 100-question MCQ accuracy evaluation"
    let tags: [TestTag] = [.bench]

    var options: [TestOption] {
        let models = ModelPathResolver.listModels()
        return [
        TestOption(
            key: "model",
            label: "Model",
            choices: models,
            defaultValue: models.first ?? ModelCatalog.gemma4E2b.relativePath
        ),
        TestOption(
            key: "backend",
            label: "Backend",
            choices: ["auto", "cpu", "gpu", "npu"],
            defaultValue: "auto"
        )
        ]
    }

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

    func registerSteps() async {
        let r = FlowRegistry.shared
        await r.register("benchmark.load_dataset",          LoadDatasetStep())
        await r.register("benchmark.answer_mcq",            AnswerMcqStep())
        await r.register("benchmark.score_accuracy",        ScoreAnswerStep())
        await r.register("benchmark.assert_accuracy_above", AssertAccuracyAboveStep())
    }
}
