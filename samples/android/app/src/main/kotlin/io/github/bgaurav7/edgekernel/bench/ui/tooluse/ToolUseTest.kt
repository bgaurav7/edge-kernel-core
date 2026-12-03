package io.github.bgaurav7.edgekernel.bench.ui.tooluse

import androidx.compose.runtime.Composable
import io.github.bgaurav7.edgekernel.bench.harness.AppContextHolder
import io.github.bgaurav7.edgekernel.bench.harness.BaseTest
import io.github.bgaurav7.edgekernel.bench.harness.FlowRegistry
import io.github.bgaurav7.edgekernel.bench.harness.ModelPathResolver
import io.github.bgaurav7.edgekernel.bench.harness.PreflightResult
import io.github.bgaurav7.edgekernel.bench.harness.ResolvedConfig
import io.github.bgaurav7.edgekernel.bench.harness.TestOption
import io.github.bgaurav7.edgekernel.bench.harness.TestTag
import io.github.bgaurav7.edgekernel.bench.harness.steps.AssertCorrectToolStep
import io.github.bgaurav7.edgekernel.bench.harness.steps.AssertFallbackStep
import io.github.bgaurav7.edgekernel.bench.harness.steps.AssertNoSideEffectStep
import io.github.bgaurav7.edgekernel.bench.harness.steps.AssertToolCallStep
import io.github.bgaurav7.edgekernel.bench.harness.steps.InjectToolFailureStep
import io.github.bgaurav7.edgekernel.bench.harness.steps.InjectToolResultStep
import io.github.bgaurav7.edgekernel.bench.harness.steps.SendWithToolsStep
import io.github.bgaurav7.edgekernel.bench.harness.steps.ValidateToolCallJsonStep

class ToolUseTest : BaseTest {

    override val id          = "tooluse"
    override val name        = "Tool Use"
    override val description = "Function calling / tool use with get_weather and get_time"
    override val tags        = listOf(TestTag.MANUAL, TestTag.AUTO)
    override val options = run {
        val models = ModelPathResolver.listModels(AppContextHolder.app)
        listOf(
        TestOption(
            key     = "model",
            label   = "Model",
            choices = models,
            default = models.first()
        ),
        TestOption(
            key     = "backend",
            label   = "Backend",
            choices = listOf("auto", "cpu", "gpu", "npu"),
            default = "auto"
        ),
        TestOption(
            key     = "tools",
            label   = "Tools",
            choices = listOf("get_weather", "get_weather,get_time"),
            default = "get_weather"
        )
    )
    }

    override suspend fun preflight(
        config: ResolvedConfig,
        onProgress: (PreflightResult) -> Unit
    ): PreflightResult {
        onProgress(PreflightResult.Checking("Checking model file…"))
        val relativePath = config.model.takeIf { it != "default" }
            ?: "litertlm/gemma-4-E2B-it.litertlm"
        val app = AppContextHolder.app
        return if (ModelPathResolver.exists(app, relativePath)) {
            PreflightResult.Ready
        } else {
            PreflightResult.Error(
                "Model not found: ${ModelPathResolver.resolve(app, relativePath)}"
            )
        }
    }

    @Composable
    override fun ManualScreen(config: ResolvedConfig) {
        ToolUseScreen(config = config)
    }

    override fun registerSteps() {
        FlowRegistry.register("tooluse.send_with_tools",           SendWithToolsStep())
        FlowRegistry.register("tooluse.inject_tool_result",        InjectToolResultStep())
        FlowRegistry.register("tooluse.inject_tool_failure",       InjectToolFailureStep())
        FlowRegistry.register("tooluse.assert_tool_called",        AssertToolCallStep())
        FlowRegistry.register("tooluse.assert_correct_tool",       AssertCorrectToolStep())
        FlowRegistry.register("tooluse.assert_fallback",           AssertFallbackStep())
        FlowRegistry.register("tooluse.assert_no_side_effect",     AssertNoSideEffectStep())
        FlowRegistry.register("tooluse.validate_tool_call_json",   ValidateToolCallJsonStep())
    }

    override fun flowFiles() = listOf(
        "tool_single.json",
        "tool_multiple.json",
        "tool_failure.json",
        "tool_chained.json",
        "tool_constrained_decode.json"
    )
}
