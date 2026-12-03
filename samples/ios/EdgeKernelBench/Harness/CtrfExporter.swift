import Foundation
#if canImport(UIKit)
import UIKit
#endif

struct CtrfExporter {

    static func write(_ report: FlowReport, ctx: FlowContext, timestamped: Bool = false) throws {
        let device = DeviceInfo.toMap()
        let tests = report.results.map { buildTestEntry($0, report: report, ctx: ctx, device: device) }
        try writeTests(tests, start: report.startMs, stop: report.stopMs, timestamped: timestamped)
    }

    static func write(_ report: BenchReport, ctx: FlowContext, timestamped: Bool = false) throws {
        let device = DeviceInfo.toMap()
        let tests = report.timingsMs.enumerated().map { i, ms in
            buildBenchEntry(iteration: i + 1, ms: ms, report: report, ctx: ctx, device: device)
        }
        try writeTests(tests, start: report.startMs, stop: report.stopMs, timestamped: timestamped)
    }

    private static func buildTestEntry(
        _ r: StepResult,
        report: FlowReport,
        ctx: FlowContext,
        device: [String: String]
    ) -> [String: Any] {
        var extra: [String: Any] = [
            "step":    r.stepType,
            "tag":     report.tag,
            "model":   ctx.config.model,
            "backend": ctx.config.backend
        ]
        r.metadata.forEach { extra[$0] = $1 }
        device.forEach { extra["device_\($0)"] = $1 }

        var entry: [String: Any] = [
            "name":     "\(report.flowName) · \(r.stepName)",
            "status":   r.passed ? "passed" : "failed",
            "duration": Int(r.durationMs),
            "suite":    report.flowName,
            "extra":    extra
        ]
        if let e = r.error { entry["message"] = e }
        return entry
    }

    private static func buildBenchEntry(
        iteration: Int,
        ms: Double,
        report: BenchReport,
        ctx: FlowContext,
        device: [String: String]
    ) -> [String: Any] {
        let idx = String(format: "%02d", iteration)
        var extra: [String: Any] = [
            "step":       report.stepType,
            "tag":        report.tag,
            "model":      ctx.config.model,
            "backend":    ctx.config.backend,
            "iteration":  iteration,
            "min_ms":     report.minMs,
            "median_ms":  report.medianMs,
            "p95_ms":     report.p95Ms,
            "max_ms":     report.maxMs
        ]
        device.forEach { extra["device_\($0)"] = $1 }
        return [
            "name":     "\(report.flowName) · iteration_\(idx)",
            "status":   "passed",
            "duration": Int(ms),
            "suite":    report.flowName,
            "extra":    extra
        ]
    }

    private static func writeTests(
        _ tests: [[String: Any]],
        start: Double,
        stop: Double,
        timestamped: Bool
    ) throws {
        let passed = tests.filter { $0["status"] as? String == "passed" }.count
        let failed = tests.filter { $0["status"] as? String == "failed" }.count

        let osVersion = ProcessInfo.processInfo.operatingSystemVersionString
        #if canImport(UIKit)
        let buildName = UIDevice.current.model
        #else
        let buildName = "macOS"
        #endif

        let payload: [String: Any] = [
            "results": [
                "tool": [
                    "name":    "EdgeKernel Sample",
                    "version": appVersion()
                ],
                "summary": [
                    "tests":   tests.count,
                    "passed":  passed,
                    "failed":  failed,
                    "pending": 0,
                    "skipped": 0,
                    "other":   0,
                    "start":   Int(start),
                    "stop":    Int(stop)
                ],
                "environment": [
                    "appName":    "EdgeKernel Sample",
                    "appVersion": appVersion(),
                    "osPlatform": "iOS",
                    "osVersion":  osVersion,
                    "buildName":  buildName
                ],
                "tests": tests
            ] as [String: Any]
        ]

        let data = try JSONSerialization.data(
            withJSONObject: payload,
            options: [.prettyPrinted, .sortedKeys]
        )
        guard let json = String(data: data, encoding: .utf8) else { return }
        try ReportStore.write(json: json, timestamped: timestamped)
    }

    static func write(
        _ results: [EdgeMMResult],
        config: ResolvedConfig,
        startMs: Double,
        stopMs: Double,
        timestamped: Bool = false
    ) throws {
        let device = DeviceInfo.toMap()
        let tests: [[String: Any]] = results.map { r in
            var extra: [String: Any] = [
                "step":     "connector.run_edgemm_sample",
                "tag":      "edgemmeval",
                "model":    config.model,
                "backend":  config.backend,
                "modality": r.sample.modality,
                "test_id":  r.sample.test_id,
                "score":    r.score,
                "metric":   r.metric
            ]
            if r.skipped { extra["skip_reason"] = r.skipReason ?? "skipped" }
            if r.completionTokens > 0 {
                extra["tokens_per_sec"]    = r.tokensPerSec
                extra["completion_tokens"] = r.completionTokens
                extra["prompt_tokens"]     = r.promptTokens
            }
            device.forEach { extra["device_\($0)"] = $1 }

            var entry: [String: Any] = [
                "name":     "edgemmeval · \(r.sample.test_id)",
                "status":   r.skipped ? "skipped" : (r.passed ? "passed" : "failed"),
                "duration": Int(r.durationMs),
                "suite":    "EdgeMMEval / \(r.sample.modality)",
                "extra":    extra
            ]
            if !r.passed && !r.skipped && !r.output.isEmpty {
                let ref = String((r.sample.reference ?? "").prefix(100))
                let got = String(r.output.prefix(100))
                entry["message"] = "expected: \(ref) | got: \(got)"
            }
            return entry
        }
        try writeTests(tests, start: startMs, stop: stopMs, timestamped: timestamped)
    }

    private static func appVersion() -> String {
        Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "0.0"
    }
}
