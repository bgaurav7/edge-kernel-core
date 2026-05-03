package com.cortexswarm.cortexkernel.bench.harness.steps

import android.app.Application
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatMessage
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatRole
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPart
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPartType
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ExecutionSettings
import com.cortexswarm.cortexkernel.bench.harness.ContextKeys
import com.cortexswarm.cortexkernel.bench.harness.EngineHolder
import com.cortexswarm.cortexkernel.bench.harness.FlowContext
import com.cortexswarm.cortexkernel.bench.harness.FlowStep
import com.cortexswarm.cortexkernel.bench.harness.StepResult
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
        val part   = ContentPart(ContentPartType.TEXT, emptyMap())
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
