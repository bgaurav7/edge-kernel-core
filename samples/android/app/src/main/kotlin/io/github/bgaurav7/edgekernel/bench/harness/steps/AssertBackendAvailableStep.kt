package io.github.bgaurav7.edgekernel.bench.harness.steps

import android.app.Application
import io.github.bgaurav7.edgekernel.bench.harness.BackendProber
import io.github.bgaurav7.edgekernel.bench.harness.FlowContext
import io.github.bgaurav7.edgekernel.bench.harness.FlowStep
import io.github.bgaurav7.edgekernel.bench.harness.StepResult

class AssertBackendAvailableStep(private val app: Application) : FlowStep {

    override val name = "backend.assert_backend_available"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val backend = (params["backend"] as? String)
            ?: return StepResult(
                stepName = "assert_backend_available", stepType = name,
                durationMs = 0.0, passed = false,
                error = "Missing required param: backend"
            )
        val t0     = System.currentTimeMillis()
        val result = BackendProber.probe(app, backend)
        val elapsed = (System.currentTimeMillis() - t0).toDouble()
        return StepResult(
            stepName   = "assert_backend_available",
            stepType   = name,
            durationMs = elapsed,
            passed     = result.available,
            error      = if (!result.available) "Backend '$backend' not available: ${result.error}" else null,
            metadata   = mapOf("backend" to backend, "available" to result.available)
        )
    }
}
