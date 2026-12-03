package io.github.bgaurav7.edgekernel.bench.ui.backend

import androidx.compose.runtime.Composable
import io.github.bgaurav7.edgekernel.bench.harness.AppContextHolder
import io.github.bgaurav7.edgekernel.bench.harness.BaseTest
import io.github.bgaurav7.edgekernel.bench.harness.FlowRegistry
import io.github.bgaurav7.edgekernel.bench.harness.ModelPathResolver
import io.github.bgaurav7.edgekernel.bench.harness.PreflightResult
import io.github.bgaurav7.edgekernel.bench.harness.ResolvedConfig
import io.github.bgaurav7.edgekernel.bench.harness.TestOption
import io.github.bgaurav7.edgekernel.bench.harness.TestTag
import io.github.bgaurav7.edgekernel.bench.harness.steps.AccumulateMetricsStep
import io.github.bgaurav7.edgekernel.bench.harness.steps.AssertBackendAvailableStep
import io.github.bgaurav7.edgekernel.bench.harness.steps.AssertBackendUsedStep
import io.github.bgaurav7.edgekernel.bench.harness.steps.RecordBackendMetricsStep
import io.github.bgaurav7.edgekernel.bench.harness.steps.RunInferenceStep
import io.github.bgaurav7.edgekernel.bench.harness.steps.SelectBackendStep

class BackendTest : BaseTest {

    override val id          = "backend"
    override val name        = "Hardware Backends"
    override val description = "CPU / GPU / NPU backend availability and performance"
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
            choices = listOf("64", "128", "256", "512"),
            default = "128"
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
        BackendScreen(config = config)
    }

    override fun registerSteps() {
        val app = AppContextHolder.app
        FlowRegistry.register("backend.select",                    SelectBackendStep(app))
        FlowRegistry.register("backend.run_inference",             RunInferenceStep())
        FlowRegistry.register("backend.record_metrics",            RecordBackendMetricsStep())
        FlowRegistry.register("backend.accumulate_metrics",        AccumulateMetricsStep())
        FlowRegistry.register("backend.assert_backend_used",       AssertBackendUsedStep())
        FlowRegistry.register("backend.assert_backend_available",  AssertBackendAvailableStep(app))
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
