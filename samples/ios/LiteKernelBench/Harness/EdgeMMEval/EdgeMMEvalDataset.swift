// EdgeMMEvalDataset.swift — collection wrapper with filter/validate helpers.

import Foundation

struct EdgeMMEvalDataset: Sendable {
    let entries: [EdgeMMSample]
    let source:  String

    init(entries: [EdgeMMSample], source: String = "metadata") {
        self.entries = entries
        self.source  = source
    }

    var size: Int { entries.count }
    subscript(_ idx: Int) -> EdgeMMSample { entries[idx] }

    func filterByModalities(_ modalities: [String]) -> EdgeMMEvalDataset {
        guard !modalities.isEmpty else { return self }
        return EdgeMMEvalDataset(
            entries: entries.filter { modalities.contains($0.modality) },
            source:  source
        )
    }

    func validate() -> [String] {
        entries.compactMap { s -> String? in
            if s.test_id.isEmpty   { return "\(s.test_id): blank test_id" }
            if s.modality.isEmpty  { return "\(s.test_id): blank modality" }
            if s.allRefs.isEmpty && s.modality != "tool_call" {
                return "\(s.test_id): no reference"
            }
            return nil
        }
    }
}
