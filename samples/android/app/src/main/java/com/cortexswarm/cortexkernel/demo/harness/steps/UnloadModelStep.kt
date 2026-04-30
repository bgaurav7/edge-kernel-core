package com.cortexswarm.cortexkernel.demo.harness.steps

import android.app.Application
import com.cortexswarm.cortexkernel.demo.harness.ContextKeys
import com.cortexswarm.cortexkernel.demo.harness.EngineHolder
import com.cortexswarm.cortexkernel.demo.harness.FlowContext
import com.cortexswarm.cortexkernel.demo.harness.FlowStep
import com.cortexswarm.cortexkernel.demo.harness.StepResult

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
