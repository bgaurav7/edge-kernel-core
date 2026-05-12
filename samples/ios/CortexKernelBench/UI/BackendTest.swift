import SwiftUI

struct BackendTest: BaseTest {

    let id          = "backend"
    let name        = "Hardware Backends"
    let description = "CPU / GPU / NPU / AUTO backend availability and performance"
    let tags: [TestTag] = [.manual, .auto, .bench]

    var options: [TestOption] {
        let models = ModelPathResolver.listModels()
        return [
        TestOption(key: "model",      label: "Model",
                   choices: models,
                   defaultValue: models.first ?? ModelCatalog.gemma4E2b.relativePath),
        TestOption(key: "backend",    label: "Backend",
                   choices: ["auto", "cpu", "gpu", "npu"], defaultValue: "auto"),
        TestOption(key: "max_tokens", label: "Max tokens",
                   choices: ["64", "128", "256", "512"], defaultValue: "128")
        ]
    }

    func preflight(
        config: ResolvedConfig,
        onProgress: @escaping (PreflightResult) -> Void
    ) async -> PreflightResult {
        onProgress(.checking("Checking model file…"))
        let relativePath = config.model == "default"
            ? "litertlm/gemma-4-E2B-it.litertlm"
            : config.model
        return ModelPathResolver.exists(relativePath)
            ? .ready
            : .error("Model not found: \(ModelPathResolver.resolve(relativePath))")
    }

    @MainActor
    func manualScreen(config: ResolvedConfig) -> AnyView {
        AnyView(BackendScreen(config: config))
    }

    func flowFiles() -> [String] {[
        "backend_availability.json",
        "backend_cpu_auto.json",
        "backend_gpu_auto.json",
        "backend_cpu_bench.json",
        "backend_gpu_bench.json",
        "backend_compare_bench.json"
    ]}

    func registerSteps() async {
        let r = FlowRegistry.shared
        await r.register("backend.select",                   SelectBackendStep())
        await r.register("backend.run_inference",            RunInferenceStep())
        await r.register("backend.record_metrics",           RecordBackendMetricsStep())
        await r.register("backend.accumulate_metrics",       AccumulateMetricsStep())
        await r.register("backend.assert_backend_used",      AssertBackendUsedStep())
        await r.register("backend.assert_backend_available", AssertBackendAvailableStep())
    }
}
