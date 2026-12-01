package io.github.bgaurav7.litekernel.bench.harness.steps

import android.app.Application
import io.github.bgaurav7.litekernel.bench.harness.ContextKeys
import io.github.bgaurav7.litekernel.bench.harness.EngineHolder
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.ModelPathResolver
import io.github.bgaurav7.litekernel.bench.harness.StepResult

class LoadModelStep(private val app: Application) : FlowStep {

    override val name = "lifecycle.load_model"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val backend      = (params["backend"] as? String) ?: ctx.config.backend
        val relativePath = ctx.config.model.takeIf { it != "default" }
            ?: "litertlm/gemma-4-E2B-it.litertlm"

        if (!ModelPathResolver.exists(app, relativePath)) {
            return StepResult(
                stepName   = "load_model",
                stepType   = name,
                durationMs = 0.0,
                passed     = false,
                error      = "Model not found: ${ModelPathResolver.resolve(app, relativePath)}"
            )
        }

        val path = ModelPathResolver.resolve(app, relativePath)
        val key  = EngineHolder.keyFor(path, backend)

        val t0 = System.currentTimeMillis()
        try {
            EngineHolder.load(path, backend)
        } catch (e: Throwable) {
            return StepResult(
                stepName   = "load_model",
                stepType   = name,
                durationMs = (System.currentTimeMillis() - t0).toDouble(),
                passed     = false,
                error      = "Backend '$backend' unavailable: ${e.message}"
            )
        }
        val durationMs = (System.currentTimeMillis() - t0).toDouble()

        ctx.data[ContextKeys.ENGINE_KEY]  = key
        ctx.data[ContextKeys.ENGINE_PATH] = path

        return StepResult(
            stepName   = "load_model",
            stepType   = name,
            durationMs = durationMs,
            passed     = true,
            metadata   = mapOf(
                "backend" to backend,
                "model"   to path.substringAfterLast('/')
            )
        )
    }
}
