package com.cortexswarm.cortexkernel.demo.ui.backend

import androidx.compose.runtime.Composable
import com.cortexswarm.cortexkernel.demo.harness.AppContextHolder
import com.cortexswarm.cortexkernel.demo.harness.ModelPathResolver
import com.cortexswarm.cortexkernel.demo.harness.PreflightResult
import com.cortexswarm.cortexkernel.demo.harness.ResolvedConfig
import com.cortexswarm.cortexkernel.demo.harness.SampleTest
import com.cortexswarm.cortexkernel.demo.harness.TestOption
import com.cortexswarm.cortexkernel.demo.harness.TestTag

class BackendTest : SampleTest {

    override val id          = "backend"
    override val name        = "Hardware Backends"
    override val description = "CPU / GPU / NPU backend availability and performance"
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
            choices = listOf("cpu", "gpu", "npu", "auto"),
            default = "cpu"
        ),
        TestOption(
            key     = "max_tokens",
            label   = "Max tokens",
            choices = listOf("64", "128", "256", "512"),
            default = "128"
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
        BackendScreen(config = config)
    }

    override fun flowFiles() = listOf(
        "backend_availability.json",
        "backend_cpu_auto.json",
        "backend_gpu_auto.json",
        "backend_cpu_bench.json",
        "backend_gpu_bench.json",
        "backend_compare_bench.json",
        "backend_npu_bench.json"
    )
}
