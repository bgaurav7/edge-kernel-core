import SwiftUI

struct BackendTest: SampleTest {

    let id          = "backend"
    let name        = "Hardware Backends"
    let description = "CPU / GPU / NPU / AUTO backend availability and performance"
    let tags: [TestTag] = [.manual, .auto, .bench]

    var options: [TestOption] {[
        TestOption(key: "model",      label: "Model",
                   choices: ["litertlm/gemma-4-E2B-it.litertlm"],
                   defaultValue: "litertlm/gemma-4-E2B-it.litertlm"),
        TestOption(key: "backend",    label: "Backend",
                   choices: ["cpu", "gpu", "npu", "auto"], defaultValue: "cpu"),
        TestOption(key: "max_tokens", label: "Max tokens",
                   choices: ["64", "128", "256", "512"], defaultValue: "128")
    ]}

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
}
