import Foundation
import SwiftUI

@MainActor
class ReportViewModel: ObservableObject {

    struct ReportEntry: Identifiable {
        let id = UUID()
        let name: String
        let status: String
        let durationMs: Int
        let suite: String
        let extra: [(key: String, value: String)]
        let message: String?

        var passed: Bool { status == "passed" }
        var stepLabel: String { name.components(separatedBy: " · ").last ?? name }
    }

    @Published var entries: [ReportEntry] = []
    @Published var passed: Int = 0
    @Published var failed: Int = 0
    @Published var elapsedMs: Double = 0
    @Published var files: [URL] = []
    @Published var currentFile: URL? = nil
    @Published var loading: Bool = false
    @Published var error: String? = nil
    @Published var timestampedReports: Bool = AppSettings.shared.timestampedReports

    init() {
        loadLatest()
    }

    func loadLatest() {
        files = ReportStore.list()
        guard let latest = files.first else { return }
        loadFile(latest)
    }

    func loadFile(_ url: URL) {
        loading = true
        error = nil
        let parsed = Result { try Self.parseSync(url: url) }
        files = ReportStore.list()
        switch parsed {
        case .success(let p):
            entries = p.entries
            self.passed = p.passed
            self.failed = p.failed
            elapsedMs = p.elapsedMs
            currentFile = url
        case .failure(let e):
            self.error = e.localizedDescription
        }
        loading = false
    }

    func deleteFile(_ url: URL) {
        ReportStore.delete(url)
        files = ReportStore.list()
        if currentFile == url {
            currentFile = nil
            entries = []
            passed = 0
            failed = 0
        }
        if currentFile == nil, let first = files.first {
            loadFile(first)
        }
    }

    func deleteAll() {
        ReportStore.deleteAll()
        files = []
        currentFile = nil
        entries = []
        passed = 0
        failed = 0
    }

    func setTimestamped(_ value: Bool) {
        timestampedReports = value
        AppSettings.shared.timestampedReports = value
    }

    private struct ParsedReport {
        let entries: [ReportEntry]
        let passed: Int
        let failed: Int
        let elapsedMs: Double
    }

    private static func parseSync(url: URL) throws -> ParsedReport {
        let data    = try Data(contentsOf: url)
        let root    = try JSONSerialization.jsonObject(with: data) as? [String: Any] ?? [:]
        let results = root["results"] as? [String: Any] ?? [:]
        let summary = results["summary"] as? [String: Any] ?? [:]
        let tests   = results["tests"] as? [[String: Any]] ?? []

        let passed  = summary["passed"] as? Int ?? 0
        let failed  = summary["failed"] as? Int ?? 0
        let start   = summary["start"] as? Double ?? 0
        let stop    = summary["stop"] as? Double ?? 0

        let entries: [ReportEntry] = tests.map { t in
            let extraDict = t["extra"] as? [String: Any] ?? [:]
            let extra = extraDict
                .map { (key: $0.key, value: "\($0.value)") }
                .sorted { $0.key < $1.key }
            return ReportEntry(
                name:       t["name"] as? String ?? "",
                status:     t["status"] as? String ?? "failed",
                durationMs: t["duration"] as? Int ?? 0,
                suite:      t["suite"] as? String ?? "",
                extra:      extra,
                message:    t["message"] as? String
            )
        }
        return ParsedReport(entries: entries, passed: passed, failed: failed, elapsedMs: stop - start)
    }
}
