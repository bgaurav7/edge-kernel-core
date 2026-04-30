import SwiftUI

struct ConnectorTest: SampleTest {

    let id          = "connector"
    let name        = "AI Connector"
    let description = "Chat, streaming, multi-turn"
    let tags: [TestTag] = [.manual, .auto, .bench]

    var options: [TestOption] {[
        TestOption(key: "model",      label: "Model",
                   choices: ["litertlm/gemma-4-E2B-it.litertlm"],
                   defaultValue: "litertlm/gemma-4-E2B-it.litertlm"),
        TestOption(key: "backend",    label: "Backend",
                   choices: ["cpu", "auto"], defaultValue: "cpu"),
        TestOption(key: "max_tokens", label: "Max tokens",
                   choices: ["256", "512", "1024", "2048"], defaultValue: "1024")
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
        AnyView(ConnectorScreen(config: config))
    }

    func flowFiles() -> [String] {[
        "connector_single_turn.json",
        "connector_multi_turn.json",
        "connector_system_prompt.json",
        "connector_streaming.json",
        "token_generation_bench.json"
    ]}
}
