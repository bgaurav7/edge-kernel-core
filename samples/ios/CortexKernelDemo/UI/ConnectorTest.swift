import SwiftUI

struct ConnectorTest: BaseTest {

    let id          = "connector"
    let name        = "AI Connector"
    let description = "Chat, streaming, multi-turn"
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
                   choices: ["256", "512", "1024", "2048"], defaultValue: "1024")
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
        AnyView(ConnectorScreen(config: config))
    }

    func flowFiles() -> [String] {[
        "connector_single_turn.json",
        "connector_multi_turn.json",
        "connector_system_prompt.json",
        "connector_streaming.json",
        "token_generation_bench.json"
    ]}

    func registerSteps() async {
        let r = FlowRegistry.shared
        await r.register("connector.create_conversation",      CreateConversationStep())
        await r.register("connector.send_message",             SendMessageStep())
        await r.register("connector.send_streaming",           SendStreamingStep())
        await r.register("connector.generate",                 GenerateStep())
        await r.register("connector.close_conversation",       CloseConversationStep())
        await r.register("connector.assert_not_empty",         AssertNotEmptyStep())
        await r.register("connector.assert_contains",          AssertContainsStep())
        await r.register("connector.assert_first_chunk_ms",    AssertFirstChunkMsStep())
        await r.register("connector.assert_context_reference", AssertContextReferenceStep())
        await r.register("connector.assert_constrained_output", AssertConstrainedOutputStep())
    }
}
