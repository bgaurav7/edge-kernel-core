// CtrfExporter.swift — writes CTRF-compliant JSON to Documents/ctrf-report.json.

import Foundation
#if canImport(UIKit)
import UIKit
#endif

struct CtrfExporter {

    static func write(_ report: FlowReport, ctx: FlowContext) throws {
        let tests = report.results.map { buildTestEntry($0, report: report, ctx: ctx) }
        try write(tests: tests, start: report.startMs, stop: report.stopMs)
    }

    static func write(_ report: BenchReport, ctx: FlowContext) throws {
        let tests = report.timingsMs.enumerated().map { i, ms in
            buildBenchEntry(iteration: i + 1, ms: ms, report: report, ctx: ctx)
        }
        try write(tests: tests, start: report.startMs, stop: report.stopMs)
    }

    private static func buildTestEntry(
        _ r: StepResult,
        report: FlowReport,
        ctx: FlowContext
    ) -> [String: Any] {
        var extra: [String: Any] = [
            "step":    r.stepType,
            "tag":     report.tag,
            "model":   ctx.config.model,
            "backend": ctx.config.backend
        ]
        r.metadata.forEach { extra[$0] = $1 }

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
        ctx: FlowContext
    ) -> [String: Any] {
        let idx = String(format: "%02d", iteration)
        return [
            "name":     "\(report.flowName) · iteration_\(idx)",
            "status":   "passed",
            "duration": Int(ms),
            "suite":    report.flowName,
            "extra": [
                "step":       report.stepType,
                "tag":        report.tag,
                "model":      ctx.config.model,
                "backend":    ctx.config.backend,
                "iteration":  iteration,
                "min_ms":     report.minMs,
                "median_ms":  report.medianMs,
                "p95_ms":     report.p95Ms,
                "max_ms":     report.maxMs
            ] as [String: Any]
        ]
    }

    private static func write(tests: [[String: Any]], start: Double, stop: Double) throws {
        let passed = tests.filter { $0["status"] as? String == "passed" }.count
        let failed = tests.filter { $0["status"] as? String == "failed" }.count

        #if canImport(UIKit)
        let osVersion = UIDevice.current.systemVersion
        let buildName = UIDevice.current.model
        #else
        let osVersion = ProcessInfo.processInfo.operatingSystemVersionString
        let buildName = "macOS"
        #endif

        let payload: [String: Any] = [
            "results": [
                "tool": [
                    "name":    "SK Sample",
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
                    "appName":    "SK Sample",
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
        let url = documentsURL().appendingPathComponent("ctrf-report.json")
        try data.write(to: url, options: .atomic)
    }

    private static func documentsURL() -> URL {
        FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
    }

    private static func appVersion() -> String {
        Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "0.0"
    }
}
