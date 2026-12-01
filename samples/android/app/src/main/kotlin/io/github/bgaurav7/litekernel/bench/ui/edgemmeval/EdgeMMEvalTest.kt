package io.github.bgaurav7.litekernel.bench.ui.edgemmeval

import androidx.compose.runtime.Composable
import io.github.bgaurav7.litekernel.bench.harness.AppContextHolder
import io.github.bgaurav7.litekernel.bench.harness.BaseTest
import io.github.bgaurav7.litekernel.bench.harness.FlowRegistry
import io.github.bgaurav7.litekernel.bench.harness.ModelPathResolver
import io.github.bgaurav7.litekernel.bench.harness.PreflightResult
import io.github.bgaurav7.litekernel.bench.harness.ResolvedConfig
import io.github.bgaurav7.litekernel.bench.harness.TestOption
import io.github.bgaurav7.litekernel.bench.harness.TestTag
import io.github.bgaurav7.litekernel.bench.ui.edgemmeval.steps.LoadEdgeMMEvalStep
import io.github.bgaurav7.litekernel.bench.ui.edgemmeval.steps.RunEdgeMMSampleStep
import io.github.bgaurav7.litekernel.bench.ui.edgemmeval.steps.ScoreEdgeMMEvalStep

class EdgeMMEvalTest : BaseTest {

    override val id          = "edgemmeval"
    override val name        = "EdgeMMEval"
    override val description = "200 samples · 7 modalities · accuracy benchmark"
    override val tags        = listOf(TestTag.AUTO)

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
            key     = "modality",
            label   = "Modality",
            choices = listOf(
                "all (200)",
                "text (39)",
                "image (34)",
                "audio (33)",
                "multiturn (24)",
                "combination (28)",
                "structured_output (30)",
                "tool_call (12)"
            ),
            default = "all (200)"
        )
    )
    }

    override suspend fun preflight(
        config: ResolvedConfig,
        onProgress: (PreflightResult) -> Unit
    ): PreflightResult {
        onProgress(PreflightResult.Checking("Checking model file…"))
        val app          = AppContextHolder.app
        val relativePath = config.model.takeIf { it != "default" }
            ?: "litertlm/gemma-4-E2B-it.litertlm"
        if (!ModelPathResolver.exists(app, relativePath)) {
            return PreflightResult.Error(
                "Model not found: ${ModelPathResolver.resolve(app, relativePath)}"
            )
        }

        onProgress(PreflightResult.Checking("Checking EdgeMMEval dataset…"))
        return try {
            val lines = app.assets.open("datasets/edgemmeval/metadata.jsonl")
                .bufferedReader().readText()
                .lines().filter { it.isNotBlank() }
            if (lines.size < 10) {
                PreflightResult.Error("Dataset too small (${lines.size} entries). Download dataset and rebuild.")
            } else {
                PreflightResult.Ready
            }
        } catch (e: Exception) {
            PreflightResult.Error("Dataset not found: datasets/edgemmeval/metadata.jsonl")
        }
    }

    @Composable
    override fun ManualScreen(config: ResolvedConfig) {
        EdgeMMEvalScreen(config = config)
    }

    override fun registerSteps() {
        FlowRegistry.register("dataset.load_edgemmeval",     LoadEdgeMMEvalStep())
        FlowRegistry.register("connector.run_edgemm_sample", RunEdgeMMSampleStep())
        FlowRegistry.register("dataset.score_edgemmeval",    ScoreEdgeMMEvalStep())
    }

    override fun flowFiles() = listOf("edgemmeval_full.json")
}
