package com.cortexswarm.cortexkernel.demo.ui.connector

import androidx.compose.runtime.Composable
import com.cortexswarm.cortexkernel.demo.harness.AppContextHolder
import com.cortexswarm.cortexkernel.demo.harness.ModelPathResolver
import com.cortexswarm.cortexkernel.demo.harness.PreflightResult
import com.cortexswarm.cortexkernel.demo.harness.ResolvedConfig
import com.cortexswarm.cortexkernel.demo.harness.SampleTest
import com.cortexswarm.cortexkernel.demo.harness.TestOption
import com.cortexswarm.cortexkernel.demo.harness.TestTag

class ConnectorTest : SampleTest {

    override val id          = "connector"
    override val name        = "AI Connector"
    override val description = "Chat, streaming, multi-turn"
    override val tags        = listOf(TestTag.MANUAL, TestTag.AUTO, TestTag.BENCH)
    override val options     = listOf(
        TestOption(
            key     = "model",
            label   = "Model",
            choices = listOf("litertlm/gemma-4-E2B-it.litertlm"),
            default = "litertlm/gemma-4-E2B-it.litertlm"
        ),
        TestOption(
            key     = "backend",
            label   = "Backend",
            choices = listOf("cpu", "auto"),
            default = "cpu"
        ),
        TestOption(
            key     = "max_tokens",
            label   = "Max tokens",
            choices = listOf("256", "512", "1024", "2048"),
            default = "1024"
        )
    )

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

    override fun flowFiles() = listOf(
        "connector_single_turn.json",
        "connector_multi_turn.json",
        "connector_system_prompt.json",
        "connector_streaming.json",
        "token_generation_bench.json"
    )
}
