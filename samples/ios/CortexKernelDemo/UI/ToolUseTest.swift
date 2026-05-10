import SwiftUI

struct ToolUseTest: BaseTest {

    let id          = "tooluse"
    let name        = "Tool Use"
    let description = "Function calling / tool use with get_weather and get_time"
    let tags: [TestTag] = [.manual, .auto]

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
        ),
        TestOption(
            key: "tools",
            label: "Tools",
            choices: ["get_weather", "get_weather,get_time"],
            defaultValue: "get_weather"
        )
        ]
    }

    func preflight(
        config: ResolvedConfig,
        onProgress: @Sendable @escaping (PreflightResult) -> Void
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
        AnyView(ToolUseScreen(config: config))
    }

    func flowFiles() -> [String] {[
        "tool_single.json",
        "tool_multiple.json",
        "tool_failure.json",
        "tool_chained.json",
        "tool_constrained_decode.json"
    ]}

    func registerSteps() async {
        let r = FlowRegistry.shared
        await r.register("tooluse.send_with_tools",         SendWithToolsStep())
        await r.register("tooluse.inject_tool_result",      InjectToolResultStep())
        await r.register("tooluse.inject_tool_failure",     InjectToolFailureStep())
        await r.register("tooluse.assert_tool_called",      AssertToolCallStep())
        await r.register("tooluse.assert_correct_tool",     AssertCorrectToolStep())
        await r.register("tooluse.assert_fallback",         AssertFallbackStep())
        await r.register("tooluse.assert_no_side_effect",   AssertNoSideEffectStep())
        await r.register("tooluse.validate_tool_call_json", ValidateToolCallJsonStep())
    }
}
