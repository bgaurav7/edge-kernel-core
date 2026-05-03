package com.cortexswarm.cortexkernel.bench.harness.steps

import android.app.Application
import com.cortexswarm.cortexkernel.bench.harness.BackendProber
import com.cortexswarm.cortexkernel.bench.harness.FlowContext
import com.cortexswarm.cortexkernel.bench.harness.FlowStep
import com.cortexswarm.cortexkernel.bench.harness.StepResult

class SelectBackendStep(private val app: Application) : FlowStep {

    override val name = "backend.select"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val requested = (params["backend"] as? String) ?: ctx.config.backend
        val probeFirst = (params["probe"] as? Boolean) ?: false

        return if (probeFirst) {
            val result = BackendProber.probe(app, requested)
            if (!result.available) {
                StepResult(
                    stepName   = "select_backend",
                    stepType   = name,
                    durationMs = 0.0,
                    passed     = false,
                    error      = "Backend '$requested' not available: ${result.error}"
                )
            } else {
                ctx.config = ctx.config.copy(backend = requested)
                StepResult(
                    stepName   = "select_backend",
                    stepType   = name,
                    durationMs = 0.0,
                    passed     = true,
                    metadata   = mapOf("backend" to requested)
                )
            }
        } else {
            ctx.config = ctx.config.copy(backend = requested)
            StepResult(
                stepName   = "select_backend",
                stepType   = name,
                durationMs = 0.0,
                passed     = true,
                metadata   = mapOf("backend" to requested)
            )
        }
    }
}
