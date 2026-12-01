package io.github.bgaurav7.litekernel.bench.ui.connector

import androidx.compose.runtime.Composable
import io.github.bgaurav7.litekernel.bench.harness.AppContextHolder
import io.github.bgaurav7.litekernel.bench.harness.BaseTest
import io.github.bgaurav7.litekernel.bench.harness.FlowRegistry
import io.github.bgaurav7.litekernel.bench.harness.ModelPathResolver
import io.github.bgaurav7.litekernel.bench.harness.PreflightResult
import io.github.bgaurav7.litekernel.bench.harness.ResolvedConfig
import io.github.bgaurav7.litekernel.bench.harness.TestOption
import io.github.bgaurav7.litekernel.bench.harness.TestTag
import io.github.bgaurav7.litekernel.bench.harness.steps.AssertConstrainedOutputStep
import io.github.bgaurav7.litekernel.bench.harness.steps.AssertContainsStep
import io.github.bgaurav7.litekernel.bench.harness.steps.AssertContextReferenceStep
import io.github.bgaurav7.litekernel.bench.harness.steps.AssertFirstChunkMsStep
import io.github.bgaurav7.litekernel.bench.harness.steps.AssertNotEmptyStep
import io.github.bgaurav7.litekernel.bench.harness.steps.CloseConversationStep
import io.github.bgaurav7.litekernel.bench.harness.steps.CreateConversationStep
import io.github.bgaurav7.litekernel.bench.harness.steps.GenerateStep
import io.github.bgaurav7.litekernel.bench.harness.steps.SendMessageStep
import io.github.bgaurav7.litekernel.bench.harness.steps.CancelStreamingStep
import io.github.bgaurav7.litekernel.bench.harness.steps.SendStreamingStep

class ConnectorTest : BaseTest {

    override val id          = "connector"
    override val name        = "AI Connector"
    override val description = "Chat, streaming, multi-turn"
    override val tags        = listOf(TestTag.MANUAL, TestTag.AUTO, TestTag.BENCH)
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
            key     = "max_tokens",
            label   = "Max tokens",
            choices = listOf("256", "512", "1024", "2048"),
            default = "1024"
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
        ConnectorScreen(config = config)
    }

    override fun registerSteps() {
        FlowRegistry.register("connector.create_conversation",       CreateConversationStep())
        FlowRegistry.register("connector.send_message",              SendMessageStep())
        FlowRegistry.register("connector.send_streaming",            SendStreamingStep())
        FlowRegistry.register("connector.generate",                  GenerateStep())
        FlowRegistry.register("connector.close_conversation",        CloseConversationStep())
        FlowRegistry.register("connector.assert_not_empty",          AssertNotEmptyStep())
        FlowRegistry.register("connector.assert_contains",           AssertContainsStep())
        FlowRegistry.register("connector.assert_first_chunk_ms",     AssertFirstChunkMsStep())
        FlowRegistry.register("connector.assert_context_reference",  AssertContextReferenceStep())
        FlowRegistry.register("connector.assert_constrained_output", AssertConstrainedOutputStep())
        FlowRegistry.register("connector.cancel_streaming",          CancelStreamingStep())
    }

    override fun flowFiles() = listOf(
        "connector_single_turn.json",
        "connector_multi_turn.json",
        "connector_system_prompt.json",
        "connector_streaming.json",
        "connector_cancel.json",
        "token_generation_bench.json"
    )
}
