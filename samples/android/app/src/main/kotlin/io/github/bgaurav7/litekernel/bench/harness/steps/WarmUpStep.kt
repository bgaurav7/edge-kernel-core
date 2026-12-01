package io.github.bgaurav7.litekernel.bench.harness.steps

import android.app.Application
import io.github.bgaurav7.litekernel.core.ai.ChatMessage
import io.github.bgaurav7.litekernel.core.ai.ChatRole
import io.github.bgaurav7.litekernel.core.ai.ContentPart
import io.github.bgaurav7.litekernel.core.ai.ContentPartType
import io.github.bgaurav7.litekernel.core.ai.ExecutionSettings
import io.github.bgaurav7.litekernel.bench.harness.ContextKeys
import io.github.bgaurav7.litekernel.bench.harness.EngineHolder
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.StepResult
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

class WarmUpStep(private val app: Application) : FlowStep {

    override val name = "lifecycle.warm_up"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val key    = ctx.data[ContextKeys.ENGINE_KEY] as? String
        val engine = key?.let { EngineHolder.get(it) }

        if (engine == null) {
            return StepResult(
                stepName   = "warm_up",
                stepType   = name,
                durationMs = 0.0,
                passed     = false,
                error      = "No engine loaded — run load_model first"
            )
        }

        val prompt = (params["prompt"] as? String) ?: "Hi"
        val part   = ContentPart(ContentPartType.TEXT)
        part.text  = prompt
        val message = ChatMessage(ChatRole.USER, listOf(part), emptyList(), emptyMap())
        val exec    = ExecutionSettings(0.1f, 4, 1.0f, emptyList(), 1, emptyList())

        return withContext(Dispatchers.IO) {
            val t0 = System.currentTimeMillis()
            val result = runCatching { engine.runCompletion(listOf(message), exec) }
            val durationMs = (System.currentTimeMillis() - t0).toDouble()

            result.fold(
                onSuccess = { r ->
                    StepResult(
                        stepName   = "warm_up",
                        stepType   = name,
                        durationMs = durationMs,
                        passed     = true,
                        metadata   = mapOf("ttft_ms" to durationMs.toLong())
                    )
                },
                onFailure = { e ->
                    StepResult(
                        stepName   = "warm_up",
                        stepType   = name,
                        durationMs = durationMs,
                        passed     = false,
                        error      = e.message ?: "runCompletion failed"
                    )
                }
            )
        }
    }
}
