package com.cortexswarm.cortexkernel.demo.harness

import android.content.Context
import android.os.Build
import org.json.JSONArray
import org.json.JSONObject
import java.io.File

object CtrfExporter {

    fun write(report: FlowReport, ctx: FlowContext, context: Context) {
        val tests = report.results.map { buildTestEntry(it, report, ctx) }
        write(tests, report.startMs, report.stopMs, context)
    }

    fun write(report: BenchReport, ctx: FlowContext, context: Context) {
        val tests = report.timingsMs.mapIndexed { i, ms ->
            buildBenchEntry(i + 1, ms, report, ctx)
        }
        write(tests, report.startMs, report.stopMs, context)
    }

    private fun buildTestEntry(
        r: StepResult,
        report: FlowReport,
        ctx: FlowContext
    ): JSONObject {
        val extra = JSONObject().apply {
            put("step",    r.stepType)
            put("tag",     report.tag)
            put("model",   ctx.config.model)
            put("backend", ctx.config.backend)
            r.metadata.forEach { (k, v) -> put(k, v) }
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
        ctx: FlowContext
    ): JSONObject {
        val idx = String.format("%02d", iteration)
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
            })
        }
    }

    private fun write(tests: List<JSONObject>, start: Double, stop: Double, context: Context) {
        val passed  = tests.count { it.optString("status") == "passed" }
        val failed  = tests.count { it.optString("status") == "failed" }
        val version = runCatching {
            context.packageManager.getPackageInfo(context.packageName, 0).versionName ?: "0.0"
        }.getOrDefault("0.0")

        val payload = JSONObject().apply {
            put("results", JSONObject().apply {
                put("tool", JSONObject().apply {
                    put("name", "SK Sample")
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
                    put("appName",    "SK Sample")
                    put("appVersion", version)
                    put("osPlatform", "Android")
                    put("osVersion",  Build.VERSION.RELEASE)
                    put("buildName",  Build.MODEL)
                })
                put("tests", JSONArray(tests))
            })
        }

        val file = File(context.getExternalFilesDir(null), "ctrf-report.json")
        file.writeText(payload.toString(2))
    }
}
