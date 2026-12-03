package io.github.bgaurav7.edgekernel.bench.harness

import android.os.SystemClock
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.flow.Flow as KtFlow
import kotlinx.coroutines.flow.receiveAsFlow

class FlowRunner {

    private val _statusChannel = Channel<StepResult>(Channel.BUFFERED)
    val statusFlow: KtFlow<StepResult> = _statusChannel.receiveAsFlow()

    suspend fun run(flow: Flow, ctx: FlowContext): FlowReport {
        val stepDefs = requireNotNull(flow.steps) { "FlowRunner requires a step-chain flow" }
        require(stepDefs.isNotEmpty()) { "FlowRunner requires a step-chain flow" }

        val startMs = System.currentTimeMillis().toDouble()
        val results = ArrayList<StepResult>(stepDefs.size)

        for (stepDef in stepDefs) {
            val shortName = stepDef.step.substringAfterLast('.')

            val step = FlowRegistry.getOrNull(stepDef.step)
            if (step == null) {
                val result = StepResult(
                    stepName   = shortName,
                    stepType   = stepDef.step,
                    durationMs = 0.0,
                    passed     = false,
                    error      = "Unregistered step type '${stepDef.step}' — add it in the owning BaseTest.registerSteps()"
                )
                results.add(result)
                _statusChannel.trySend(result)
                break
            }

            val params = stepDef.paramsMap

            // ── HOT PATH ─────────────────────────────────────────────────────
            val t0ns       = SystemClock.elapsedRealtimeNanos()
            val output     = step.run(ctx, params)
            val durationMs = (SystemClock.elapsedRealtimeNanos() - t0ns) / 1_000_000.0
            // ── END HOT PATH ─────────────────────────────────────────────────

            val result = StepResult(
                stepName   = shortName,
                stepType   = stepDef.step,
                durationMs = durationMs,
                passed     = output.passed,
                error      = output.error,
                metadata   = output.metadata
            )
            results.add(result)
            _statusChannel.trySend(result)
            if (!result.passed) break
        }

        return FlowReport(
            flowName = flow.flow,
            tag      = flow.tag,
            results  = results,
            startMs  = startMs,
            stopMs   = System.currentTimeMillis().toDouble()
        )
    }
}
