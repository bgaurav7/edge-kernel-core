package io.github.bgaurav7.litekernel.bench.harness

import android.content.Context
import android.os.Build
import org.json.JSONArray
import org.json.JSONObject

object CtrfExporter {

    fun write(report: FlowReport, ctx: FlowContext, context: Context, timestamped: Boolean = false) {
        val device = DeviceInfo.toMap()
        val tests = report.results.map { buildTestEntry(it, report, ctx, device) }
        writeTests(tests, report.startMs, report.stopMs, context, timestamped)
    }

    fun write(report: BenchReport, ctx: FlowContext, context: Context, timestamped: Boolean = false) {
        val device = DeviceInfo.toMap()
        val tests = report.timingsMs.mapIndexed { i, ms ->
            buildBenchEntry(i + 1, ms, report, ctx, device)
        }
        writeTests(tests, report.startMs, report.stopMs, context, timestamped)
    }

    private fun buildTestEntry(
        r: StepResult,
        report: FlowReport,
        ctx: FlowContext,
        device: Map<String, String>
    ): JSONObject {
        val extra = JSONObject().apply {
            put("step",    r.stepType)
            put("tag",     report.tag)
            put("model",   ctx.config.model)
            put("backend", ctx.config.backend)
            r.metadata.forEach { (k, v) -> put(k, v) }
            device.forEach { (k, v) -> put("device_$k", v) }
        }
        return JSONObject().apply {
            put("name",     "${report.flowName} · ${r.stepName}")
            put("status",   if (r.passed) "passed" else "failed")
            put("duration", r.durationMs.toLong())
            put("suite",    report.flowName)
            put("extra",    extra)
            r.error?.let { put("message", it) }
        }
    }

    private fun buildBenchEntry(
        iteration: Int,
        ms: Double,
        report: BenchReport,
        ctx: FlowContext,
        device: Map<String, String>
    ): JSONObject {
        val idx = String.format("%03d", iteration)
        return JSONObject().apply {
            put("name",     "${report.flowName} · iteration_$idx")
            put("status",   "passed")
            put("duration", ms.toLong())
            put("suite",    report.flowName)
            put("extra", JSONObject().apply {
                put("step",      report.stepType)
                put("tag",       report.tag)
                put("model",     ctx.config.model)
                put("backend",   ctx.config.backend)
                put("iteration", iteration)
                put("min_ms",    report.minMs)
                put("median_ms", report.medianMs)
                put("p95_ms",    report.p95Ms)
                put("max_ms",    report.maxMs)
                device.forEach { (k, v) -> put("device_$k", v) }
            })
        }
    }

    private fun writeTests(
        tests: List<JSONObject>,
        start: Double,
        stop: Double,
        context: Context,
        timestamped: Boolean
    ) {
        val passed  = tests.count { it.optString("status") == "passed" }
        val failed  = tests.count { it.optString("status") == "failed" }
        val version = runCatching {
            context.packageManager.getPackageInfo(context.packageName, 0).versionName ?: "0.0"
        }.getOrDefault("0.0")

        val payload = JSONObject().apply {
            put("results", JSONObject().apply {
                put("tool", JSONObject().apply {
                    put("name", "LiteKernel Sample")
                    put("version", version)
                })
                put("summary", JSONObject().apply {
                    put("tests",   tests.size)
                    put("passed",  passed)
                    put("failed",  failed)
                    put("pending", 0)
                    put("skipped", 0)
                    put("other",   0)
                    put("start",   start.toLong())
                    put("stop",    stop.toLong())
                })
                put("environment", JSONObject().apply {
                    put("appName",    "LiteKernel Sample")
                    put("appVersion", version)
                    put("osPlatform", "Android")
                    put("osVersion",  Build.VERSION.RELEASE)
                    put("buildName",  Build.MODEL)
                })
                put("tests", JSONArray(tests))
            })
        }

        ReportStore.write(payload.toString(2), context, timestamped)
    }
}
