import SwiftUI

struct ModelLifecycleTest: BaseTest {

    let id          = "model_lifecycle"
    let name        = "Model Lifecycle"
    let description = "Load, warm-up, and unload the model engine"
    let tags: [TestTag]     = [.manual, .auto]
    let options: [TestOption] = [
        TestOption(key: "model",   label: "Model",
                   choices:      ["litertlm/gemma-4-E2B-it.litertlm"],
                   defaultValue: "litertlm/gemma-4-E2B-it.litertlm"),
        TestOption(key: "backend", label: "Backend",
                   choices:      ["auto", "cpu", "gpu", "npu"],
                   defaultValue: "auto")
    ]

    func preflight(
        config: ResolvedConfig,
        onProgress: @Sendable @escaping (PreflightResult) -> Void
    ) async -> PreflightResult {
        onProgress(.checking("Checking model file…"))
        let relativePath = config.model == "default"
            ? ModelCatalog.gemma4E2b.relativePath
            : config.model
        guard ModelPathResolver.exists(relativePath) else {
            return .error("Model not found: \(ModelPathResolver.resolve(relativePath))")
        }
        return .ready
    }

    @MainActor func manualScreen(config: ResolvedConfig) -> AnyView {
        AnyView(ModelLifecycleScreen(config: config))
    }

    func flowFiles() -> [String] {
        ["lifecycle_load_unload.json",
         "lifecycle_warmup_bench.json",
         "lifecycle_backend_compare.json"]
    }
}
