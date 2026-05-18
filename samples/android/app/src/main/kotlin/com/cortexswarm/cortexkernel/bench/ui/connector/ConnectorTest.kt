package com.cortexswarm.cortexkernel.bench.ui.connector

import androidx.compose.runtime.Composable
import com.cortexswarm.cortexkernel.bench.harness.AppContextHolder
import com.cortexswarm.cortexkernel.bench.harness.BaseTest
import com.cortexswarm.cortexkernel.bench.harness.FlowRegistry
import com.cortexswarm.cortexkernel.bench.harness.ModelPathResolver
import com.cortexswarm.cortexkernel.bench.harness.PreflightResult
import com.cortexswarm.cortexkernel.bench.harness.ResolvedConfig
import com.cortexswarm.cortexkernel.bench.harness.TestOption
import com.cortexswarm.cortexkernel.bench.harness.TestTag
import com.cortexswarm.cortexkernel.bench.harness.steps.AssertConstrainedOutputStep
import com.cortexswarm.cortexkernel.bench.harness.steps.AssertContainsStep
import com.cortexswarm.cortexkernel.bench.harness.steps.AssertContextReferenceStep
import com.cortexswarm.cortexkernel.bench.harness.steps.AssertFirstChunkMsStep
import com.cortexswarm.cortexkernel.bench.harness.steps.AssertNotEmptyStep
import com.cortexswarm.cortexkernel.bench.harness.steps.CloseConversationStep
import com.cortexswarm.cortexkernel.bench.harness.steps.CreateConversationStep
import com.cortexswarm.cortexkernel.bench.harness.steps.GenerateStep
import com.cortexswarm.cortexkernel.bench.harness.steps.SendMessageStep
import com.cortexswarm.cortexkernel.bench.harness.steps.CancelStreamingStep
import com.cortexswarm.cortexkernel.bench.harness.steps.SendStreamingStep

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
