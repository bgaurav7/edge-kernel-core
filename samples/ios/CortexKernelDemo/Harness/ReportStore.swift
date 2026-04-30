import Foundation

struct ReportStore {

    private static let maxTimestamped = 5
    private static let dirName = "reports"

    private static func dir() -> URL {
        let docs = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
        let d = docs.appendingPathComponent(dirName)
        try? FileManager.default.createDirectory(at: d, withIntermediateDirectories: true)
        return d
    }

    static func write(json: String, timestamped: Bool) throws {
        let d = dir()
        let fmt = ISO8601DateFormatter()
        fmt.formatOptions = [.withFullDate, .withTime, .withColonSeparatorInTime]
        let ts = fmt.string(from: Date()).replacingOccurrences(of: ":", with: "")
        let name = timestamped ? "ctrf-\(ts).json" : "ctrf-report.json"
        guard let data = json.data(using: .utf8) else { return }
        try data.write(to: d.appendingPathComponent(name), options: .atomic)
        if timestamped { prune(dir: d) }
    }

    static func list() -> [URL] {
        (try? FileManager.default.contentsOfDirectory(
            at: dir(),
            includingPropertiesForKeys: [.contentModificationDateKey],
            options: .skipsHiddenFiles
        ))?.filter { $0.pathExtension == "json" }
          .sorted { u1, u2 in
            let d1 = (try? u1.resourceValues(forKeys: [.contentModificationDateKey]))?.contentModificationDate ?? .distantPast
            let d2 = (try? u2.resourceValues(forKeys: [.contentModificationDateKey]))?.contentModificationDate ?? .distantPast
            return d1 > d2
        } ?? []
    }

    static func delete(_ url: URL) {
        try? FileManager.default.removeItem(at: url)
    }

    static func deleteAll() {
        list().forEach { try? FileManager.default.removeItem(at: $0) }
    }

    private static func prune(dir: URL) {
        let timestamped = (try? FileManager.default.contentsOfDirectory(
            at: dir,
            includingPropertiesForKeys: [.contentModificationDateKey],
            options: .skipsHiddenFiles
        ))?.filter { $0.lastPathComponent.hasPrefix("ctrf-") && $0.lastPathComponent != "ctrf-report.json" }
          .sorted { u1, u2 in
            let d1 = (try? u1.resourceValues(forKeys: [.contentModificationDateKey]))?.contentModificationDate ?? .distantPast
            let d2 = (try? u2.resourceValues(forKeys: [.contentModificationDateKey]))?.contentModificationDate ?? .distantPast
            return d1 > d2
        } ?? []
        timestamped.dropFirst(maxTimestamped).forEach { try? FileManager.default.removeItem(at: $0) }
    }
}
