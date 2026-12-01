package io.github.bgaurav7.litekernel.bench.ui.perf

import androidx.compose.runtime.Composable
import io.github.bgaurav7.litekernel.bench.harness.AppContextHolder
import io.github.bgaurav7.litekernel.bench.harness.BaseTest
import io.github.bgaurav7.litekernel.bench.harness.FlowRegistry
import io.github.bgaurav7.litekernel.bench.harness.ModelPathResolver
import io.github.bgaurav7.litekernel.bench.harness.PreflightResult
import io.github.bgaurav7.litekernel.bench.harness.ResolvedConfig
import io.github.bgaurav7.litekernel.bench.harness.TestOption
import io.github.bgaurav7.litekernel.bench.harness.TestTag
import io.github.bgaurav7.litekernel.bench.harness.steps.BenchGenerateStep
import io.github.bgaurav7.litekernel.bench.harness.steps.MeasurePrefillStep
import io.github.bgaurav7.litekernel.bench.harness.steps.RecordPerfMetricsStep

class PerformanceBenchTest : BaseTest {
    override val id          = "perf_bench"
    override val name        = "Performance Benchmark"
    override val description = "TTFT · tok/s · prefill · memory across iterations"
    override val tags        = listOf(TestTag.BENCH)
    override val options = run {
        val models = ModelPathResolver.listModels(AppContextHolder.app)
        listOf(
        TestOption(key = "model", label = "Model",
            choices = models,
            default = models.first()),
        TestOption(key = "backend", label = "Backend",
            choices = listOf("auto", "cpu", "gpu", "npu"), default = "auto"),
        TestOption(key = "iterations", label = "Iterations",
            choices = listOf("5", "10", "20"), default = "10"),
        TestOption(key = "prompt_type", label = "Prompt",
            choices = listOf("short", "long"), default = "short")
        )
    }

    override suspend fun preflight(config: ResolvedConfig, onProgress: (PreflightResult) -> Unit): PreflightResult {
        onProgress(PreflightResult.Checking("Checking model file…"))
        val rel = config.model.takeIf { it != "default" } ?: "litertlm/gemma-4-E2B-it.litertlm"
        val app = AppContextHolder.app
        return if (ModelPathResolver.exists(app, rel)) PreflightResult.Ready
               else PreflightResult.Error("Model not found: ${ModelPathResolver.resolve(app, rel)}")
    }

    override fun registerSteps() {
        FlowRegistry.register("perf.generate",        BenchGenerateStep())
        FlowRegistry.register("perf.measure_prefill", MeasurePrefillStep())
        FlowRegistry.register("perf.record_metrics",  RecordPerfMetricsStep())
    }

    @Composable
    override fun ManualScreen(config: ResolvedConfig) { PerfBenchScreen(config = config) }

    override fun flowFiles() = listOf("perf_token_gen.json", "perf_token_gen_long.json")
}
