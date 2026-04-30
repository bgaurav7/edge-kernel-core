package com.cortexswarm.cortexkernel.demo.ui.tooluse

import androidx.compose.runtime.Composable
import com.cortexswarm.cortexkernel.demo.harness.AppContextHolder
import com.cortexswarm.cortexkernel.demo.harness.BaseTest
import com.cortexswarm.cortexkernel.demo.harness.ModelPathResolver
import com.cortexswarm.cortexkernel.demo.harness.PreflightResult
import com.cortexswarm.cortexkernel.demo.harness.ResolvedConfig
import com.cortexswarm.cortexkernel.demo.harness.TestOption
import com.cortexswarm.cortexkernel.demo.harness.TestTag

class ToolUseTest : BaseTest {

    override val id          = "tooluse"
    override val name        = "Tool Use"
    override val description = "Function calling / tool use with get_weather and get_time"
    override val tags        = listOf(TestTag.MANUAL, TestTag.AUTO)
    override val options     = listOf(
        TestOption(
            key     = "model",
            label   = "Model",
            choices = listOf("litertlm/gemma-4-E2B-it.litertlm"),
            default = "litertlm/gemma-4-E2B-it.litertlm"
        ),
        TestOption(
            key     = "tools",
            label   = "Tools",
            choices = listOf("get_weather", "get_weather,get_time"),
            default = "get_weather"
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
        ToolUseScreen(config = config)
    }

    override fun flowFiles() = listOf(
        "tool_single.json",
        "tool_multiple.json",
        "tool_failure.json",
        "tool_chained.json",
        "tool_constrained_decode.json"
    )
}
