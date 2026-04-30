import SwiftUI

// StepResult Identifiable conformance for use in ForEach
extension StepResult: Identifiable {
    public var id: String { stepName + stepType }
}

struct ReportScreen: View {
    let report: FlowReport
    let config: ResolvedConfig

    @State private var showShareSheet = false
    @State private var shareURL: URL?

    var body: some View {
        ScrollView {
            LazyVStack(alignment: .leading, spacing: 0) {
                // Summary
                VStack(alignment: .leading, spacing: 8) {
                    HStack(spacing: 8) {
                        StatusChip("\(passedCount) passed",        color: Color(red: 0.39, green: 0.60, blue: 0.13))
                        StatusChip("\(failedCount) failed",        color: Color(red: 0.89, green: 0.29, blue: 0.29))
                        StatusChip("\(report.results.count) total", color: .gray)
                    }
                    Text(String(format: "Elapsed %.1fs", elapsed))
                        .font(.caption).foregroundStyle(.secondary)
                }
                .padding()

                Divider()

                // Results grouped by suite
                ForEach(groupedSuites, id: \.0) { suite, results in
                    VStack(alignment: .leading, spacing: 4) {
                        Text(suite)
                            .font(.subheadline).fontWeight(.medium)
                            .padding(.horizontal)
                            .padding(.top, 12)
                        ForEach(results) { result in
                            ReportRowView(result: result)
                                .padding(.horizontal)
                        }
                    }
                }

                // Export button
                Button {
                    exportReport()
                } label: {
                    Text("Export JSON")
                        .frame(maxWidth: .infinity)
                }
                .buttonStyle(.borderedProminent)
                .padding()
            }
        }
        .navigationTitle("Run results")
        .navigationBarTitleDisplayMode(.inline)
        .sheet(isPresented: $showShareSheet) {
            if let url = shareURL {
                ShareSheet(url: url)
            }
        }
    }

    private var passedCount: Int { report.results.filter { $0.passed }.count }
    private var failedCount: Int { report.results.filter { !$0.passed }.count }
    private var elapsed: Double  { (report.stopMs - report.startMs) / 1000 }

    private var groupedSuites: [(String, [StepResult])] {
        var seen = [String]()
        var dict = [String: [StepResult]]()
        for r in report.results {
            let suite = r.stepType.components(separatedBy: ".").first ?? r.stepType
            if dict[suite] == nil { seen.append(suite); dict[suite] = [] }
            dict[suite]!.append(r)
        }
        return seen.compactMap { k in dict[k].map { (k, $0) } }
    }

    private func exportReport() {
        let docs = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
        let url = docs.appendingPathComponent("ctrf-report.json")
        if FileManager.default.fileExists(atPath: url.path) {
            shareURL = url
            showShareSheet = true
        }
    }
}

// ── Report row ─────────────────────────────────────────────────────────────

struct ReportRowView: View {
    let result: StepResult

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            HStack {
                Circle()
                    .fill(result.passed
                        ? Color(red: 0.39, green: 0.60, blue: 0.13)
                        : Color(red: 0.89, green: 0.29, blue: 0.29))
                    .frame(width: 7, height: 7)
                Text(result.stepName).font(.subheadline)
                Spacer()
                Text("\(Int(result.durationMs))ms")
                    .font(.caption).monospaced().foregroundStyle(.secondary)
            }
            if let err = result.error {
                Text(err).font(.caption).foregroundStyle(.red)
                    .padding(.leading, 13)
            }
        }
        .padding(.vertical, 3)
    }
}

// ── Share sheet ────────────────────────────────────────────────────────────

struct ShareSheet: UIViewControllerRepresentable {
    let url: URL
    func makeUIViewController(context: Context) -> UIActivityViewController {
        UIActivityViewController(activityItems: [url], applicationActivities: nil)
    }
    func updateUIViewController(_ vc: UIActivityViewController, context: Context) {}
}
