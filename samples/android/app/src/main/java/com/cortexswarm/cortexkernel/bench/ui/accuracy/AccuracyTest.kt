package com.cortexswarm.cortexkernel.bench.ui.accuracy

import androidx.compose.runtime.Composable
import com.cortexswarm.cortexkernel.bench.harness.AppContextHolder
import com.cortexswarm.cortexkernel.bench.harness.BaseTest
import com.cortexswarm.cortexkernel.bench.harness.FlowRegistry
import com.cortexswarm.cortexkernel.bench.harness.ModelPathResolver
import com.cortexswarm.cortexkernel.bench.harness.PreflightResult
import com.cortexswarm.cortexkernel.bench.harness.ResolvedConfig
import com.cortexswarm.cortexkernel.bench.harness.TestOption
import com.cortexswarm.cortexkernel.bench.harness.TestTag
import com.cortexswarm.cortexkernel.bench.harness.steps.AnswerMcqStep
import com.cortexswarm.cortexkernel.bench.harness.steps.AssertAccuracyAboveStep
import com.cortexswarm.cortexkernel.bench.harness.steps.LoadDatasetStep
import com.cortexswarm.cortexkernel.bench.harness.steps.ScoreAnswerStep

class AccuracyTest : BaseTest {

    override val id          = "accuracy"
    override val name        = "Accuracy Benchmark"
    override val description = "MMLU 100-question MCQ accuracy evaluation"
    override val tags        = listOf(TestTag.BENCH)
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
        AccuracyScreen(config = config)
    }

    override fun registerSteps() {
        FlowRegistry.register("benchmark.load_dataset",          LoadDatasetStep())
        FlowRegistry.register("benchmark.answer_mcq",            AnswerMcqStep())
        FlowRegistry.register("benchmark.score_accuracy",        ScoreAnswerStep())
        FlowRegistry.register("benchmark.assert_accuracy_above", AssertAccuracyAboveStep())
    }

    override fun flowFiles() = listOf("accuracy_mmlu.json")
}
