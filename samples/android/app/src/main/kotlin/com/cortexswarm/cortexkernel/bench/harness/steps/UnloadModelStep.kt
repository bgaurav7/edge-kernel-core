package com.cortexswarm.cortexkernel.bench.harness.steps

import android.app.Application
import com.cortexswarm.cortexkernel.bench.harness.ContextKeys
import com.cortexswarm.cortexkernel.bench.harness.EngineHolder
import com.cortexswarm.cortexkernel.bench.harness.FlowContext
import com.cortexswarm.cortexkernel.bench.harness.FlowStep
import com.cortexswarm.cortexkernel.bench.harness.StepResult

class UnloadModelStep(private val app: Application) : FlowStep {

    override val name = "lifecycle.unload_model"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val key = ctx.data[ContextKeys.ENGINE_KEY] as? String
            ?: return StepResult(
                stepName   = "unload_model",
                stepType   = name,
                durationMs = 0.0,
                passed     = false,
                error      = "No engine_key in context — run load_model first"
            )

        EngineHolder.unload(key)
        ctx.data.remove(ContextKeys.ENGINE_KEY)
        ctx.data.remove(ContextKeys.ENGINE_PATH)

        return StepResult(
            stepName   = "unload_model",
            stepType   = name,
            durationMs = 0.0,
            passed     = true
        )
    }
}
