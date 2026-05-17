package com.cortexswarm.cortexkernel.bench.ui.lifecycle

import androidx.compose.runtime.Composable
import com.cortexswarm.cortexkernel.bench.harness.AppContextHolder
import com.cortexswarm.cortexkernel.bench.harness.ModelPathResolver
import com.cortexswarm.cortexkernel.bench.harness.PreflightResult
import com.cortexswarm.cortexkernel.bench.harness.ResolvedConfig
import com.cortexswarm.cortexkernel.bench.harness.BaseTest
import com.cortexswarm.cortexkernel.bench.harness.TestOption
import com.cortexswarm.cortexkernel.bench.harness.TestTag

class ModelLifecycleTest : BaseTest {

    override val id          = "model_lifecycle"
    override val name        = "Model Lifecycle"
    override val description = "Load, warm-up, and unload the model engine"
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
        ModelLifecycleScreen(config = config)
    }

    override fun flowFiles() = listOf(
        "lifecycle_load_unload.json",
        "lifecycle_warmup_bench.json",
        "lifecycle_backend_compare.json"
    )
}
