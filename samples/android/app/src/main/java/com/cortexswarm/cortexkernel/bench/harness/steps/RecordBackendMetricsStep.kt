package com.cortexswarm.cortexkernel.bench.harness.steps

import com.cortexswarm.cortexkernel.bench.harness.ContextKeys
import com.cortexswarm.cortexkernel.bench.harness.DeviceInfo
import com.cortexswarm.cortexkernel.bench.harness.FlowContext
import com.cortexswarm.cortexkernel.bench.harness.FlowStep
import com.cortexswarm.cortexkernel.bench.harness.StepResult

class RecordBackendMetricsStep : FlowStep {

    override val name = "backend.record_metrics"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val backend      = ctx.config.backend
        val ttftMs       = ctx.data[ContextKeys.LAST_TTFT_MS]    as? Double ?: 0.0
        val totalMs      = ctx.data[ContextKeys.LAST_TOTAL_MS]   as? Double ?: 0.0
        val tokenCount   = ctx.data[ContextKeys.LAST_TOKEN_COUNT] as? Int   ?: 0
        val decodeMs     = totalMs - ttftMs
        val tokensPerSec = if (decodeMs > 0) tokenCount * 1000.0 / decodeMs else 0.0

        val label = params["label"] as? String ?: backend

        @Suppress("UNCHECKED_CAST")
        val metricsStore = ctx.data.getOrPut(ContextKeys.BACKEND_METRICS) { mutableMapOf<String, Any>() }
            as MutableMap<String, Any>

        metricsStore[label] = mapOf(
            "backend"        to backend,
            "ttft_ms"        to ttftMs,
            "total_ms"       to totalMs,
            "token_count"    to tokenCount,
            "tokens_per_sec" to tokensPerSec,
            "device"         to DeviceInfo.toMap()
        )

        return StepResult(
            stepName   = "record_backend_metrics",
            stepType   = name,
            durationMs = 0.0,
            passed     = true,
            metadata   = mapOf(
                "label"          to label,
                "backend"        to backend,
                "ttft_ms"        to ttftMs,
                "total_ms"       to totalMs,
                "token_count"    to tokenCount,
                "tokens_per_sec" to tokensPerSec
            )
        )
    }
}
