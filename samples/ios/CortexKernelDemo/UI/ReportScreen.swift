import SwiftUI

struct ReportScreen: View {

    @StateObject private var vm = ReportViewModel()
    @State private var expandedIds = Set<UUID>()
    @State private var showSettings = false
    @State private var fileToDelete: URL? = nil
    @State private var showShareSheet = false
    @State private var shareURL: URL?

    var body: some View {
        ScrollView {
            LazyVStack(alignment: .leading, spacing: 0) {
                if vm.loading {
                    ProgressView()
                        .frame(maxWidth: .infinity)
                        .padding(32)
                } else if vm.entries.isEmpty {
                    emptyState
                } else {
                    summarySection
                    Divider()
                    resultsSection
                }

                if !vm.files.isEmpty {
                    Divider().padding(.top, 8)
                    filesSection
                }

                exportButton
            }
        }
        .navigationTitle("Run results")
        .navigationBarTitleDisplayMode(.inline)
        .toolbar {
            ToolbarItem(placement: .topBarTrailing) {
                Button { showSettings = true } label: {
                    Image(systemName: "gearshape")
                }
            }
        }
        .sheet(isPresented: $showSettings) {
            settingsSheet
        }
        .sheet(isPresented: $showShareSheet, onDismiss: { shareURL = nil }) {
            if let url = shareURL { ShareSheet(url: url) }
        }
        .confirmationDialog("Delete \(fileToDelete?.lastPathComponent ?? "")?",
                            isPresented: Binding(
                                get: { fileToDelete != nil },
                                set: { if !$0 { fileToDelete = nil } }
                            ),
                            titleVisibility: .visible) {
            Button("Delete", role: .destructive) {
                if let url = fileToDelete { vm.deleteFile(url) }
                fileToDelete = nil
            }
            Button("Cancel", role: .cancel) { fileToDelete = nil }
        }
    }

    // ── Summary ──────────────────────────────────────────────────────────────

    private var summarySection: some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack(spacing: 8) {
                StatusChip("\(vm.passed) passed",          color: Color(red: 0.39, green: 0.60, blue: 0.13))
                StatusChip("\(vm.failed) failed",          color: Color(red: 0.89, green: 0.29, blue: 0.29))
                StatusChip("\(vm.entries.count) total",    color: .gray)
            }
            Text(String(format: "Elapsed %.1fs", vm.elapsedMs / 1000))
                .font(.caption).foregroundStyle(.secondary)
        }
        .padding()
    }

    // ── Results ───────────────────────────────────────────────────────────────

    private var resultsSection: some View {
        let grouped = orderedGroups(vm.entries)
        return ForEach(grouped, id: \.0) { suite, entries in
            VStack(alignment: .leading, spacing: 4) {
                Text(suite)
                    .font(.subheadline).fontWeight(.medium)
                    .padding(.horizontal)
                    .padding(.top, 12)
                ForEach(entries) { entry in
                    ReportEntryRow(
                        entry: entry,
                        expanded: expandedIds.contains(entry.id),
                        onToggle: { toggle(entry.id) }
                    )
                    .padding(.horizontal)
                }
            }
        }
    }

    private func toggle(_ id: UUID) {
        if expandedIds.contains(id) { expandedIds.remove(id) }
        else { expandedIds.insert(id) }
    }

    private func orderedGroups(_ entries: [ReportViewModel.ReportEntry]) -> [(String, [ReportViewModel.ReportEntry])] {
        var seen = [String]()
        var dict = [String: [ReportViewModel.ReportEntry]]()
        for e in entries {
            if dict[e.suite] == nil { seen.append(e.suite); dict[e.suite] = [] }
            dict[e.suite]!.append(e)
        }
        return seen.compactMap { k in dict[k].map { (k, $0) } }
    }

    // ── Files ─────────────────────────────────────────────────────────────────

    private var filesSection: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text("SAVED REPORTS")
                .font(.caption).foregroundStyle(.secondary)
                .padding(.horizontal)
                .padding(.top, 12)
            ForEach(vm.files, id: \.lastPathComponent) { url in
                ReportFileRow(
                    url: url,
                    isActive: url == vm.currentFile,
                    onLoad: { vm.loadFile(url) },
                    onDelete: { fileToDelete = url }
                )
                .padding(.horizontal)
            }
        }
    }

    // ── Export ────────────────────────────────────────────────────────────────

    private var exportButton: some View {
        Button {
            if let url = vm.currentFile {
                shareURL = url
                showShareSheet = true
            }
        } label: {
            Text("Export JSON").frame(maxWidth: .infinity)
        }
        .buttonStyle(.borderedProminent)
        .disabled(vm.currentFile == nil)
        .padding()
    }

    // ── Empty ─────────────────────────────────────────────────────────────────

    private var emptyState: some View {
        Group {
            if let err = vm.error {
                Text(err).font(.caption).foregroundStyle(.red).padding()
            } else {
                Text("No report found.")
                    .foregroundStyle(.secondary)
                    .frame(maxWidth: .infinity)
                    .padding(32)
            }
        }
    }

    // ── Settings sheet ────────────────────────────────────────────────────────

    private var settingsSheet: some View {
        NavigationStack {
            Form {
                Section {
                    Toggle("Timestamped reports", isOn: Binding(
                        get: { vm.timestampedReports },
                        set: { vm.setTimestamped($0) }
                    ))
                    Text("Save each run as a separate file (max 5 kept).")
                        .font(.caption).foregroundStyle(.secondary)
                }
                if !vm.files.isEmpty {
                    Section {
                        Button("Delete All Reports", role: .destructive) {
                            vm.deleteAll()
                            showSettings = false
                        }
                    }
                }
            }
            .navigationTitle("Report Settings")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .topBarTrailing) {
                    Button("Done") { showSettings = false }
                }
            }
        }
        .presentationDetents([.medium])
    }
}

// ── Entry row ─────────────────────────────────────────────────────────────────

private struct ReportEntryRow: View {
    let entry: ReportViewModel.ReportEntry
    let expanded: Bool
    let onToggle: () -> Void

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            HStack {
                Circle()
                    .fill(entry.passed
                        ? Color(red: 0.39, green: 0.60, blue: 0.13)
                        : Color(red: 0.89, green: 0.29, blue: 0.29))
                    .frame(width: 7, height: 7)
                Text(entry.stepLabel).font(.subheadline)
                Spacer()
                Text("\(entry.durationMs)ms")
                    .font(.caption).monospaced().foregroundStyle(.secondary)
                Image(systemName: expanded ? "chevron.up" : "chevron.right")
                    .font(.caption2).foregroundStyle(.secondary)
            }
            if let err = entry.message {
                Text(err).font(.caption).foregroundStyle(.red).padding(.leading, 13)
            }
            if expanded {
                let display = entry.extra.filter { !$0.key.hasPrefix("device_") }
                if !display.isEmpty {
                    VStack(alignment: .leading, spacing: 3) {
                        ForEach(display, id: \.key) { pair in
                            HStack(alignment: .top) {
                                Text(pair.key.uppercased())
                                    .font(.caption2).foregroundStyle(.secondary)
                                    .frame(width: 85, alignment: .leading)
                                Text(pair.value)
                                    .font(.caption).monospaced()
                                    .fixedSize(horizontal: false, vertical: true)
                            }
                        }
                    }
                    .padding(8)
                    .background(Color(.secondarySystemGroupedBackground).opacity(0.6))
                    .clipShape(RoundedRectangle(cornerRadius: 4))
                    .padding(.leading, 13)
                }
            }
        }
        .padding(.vertical, 3)
        .contentShape(Rectangle())
        .onTapGesture { onToggle() }
    }
}

// ── File row ──────────────────────────────────────────────────────────────────

private struct ReportFileRow: View {
    let url: URL
    let isActive: Bool
    let onLoad: () -> Void
    let onDelete: () -> Void

    var body: some View {
        HStack {
            VStack(alignment: .leading, spacing: 2) {
                Text(url.lastPathComponent)
                    .font(.caption).monospaced()
                    .fontWeight(isActive ? .semibold : .regular)
                if let size = fileSize {
                    Text(size).font(.caption2).foregroundStyle(.secondary)
                }
            }
            Spacer()
            if isActive {
                Circle().fill(Color(red: 0.39, green: 0.60, blue: 0.13)).frame(width: 7, height: 7)
                    .padding(.trailing, 4)
            }
            Button { onDelete() } label: {
                Image(systemName: "trash").font(.caption).foregroundStyle(.red)
            }
            .buttonStyle(.plain)
            .padding(.leading, 4)
        }
        .padding(.vertical, 4)
        .contentShape(Rectangle())
        .onTapGesture { onLoad() }
    }

    private var fileSize: String? {
        let attrs = try? FileManager.default.attributesOfItem(atPath: url.path)
        guard let bytes = attrs?[.size] as? Int64 else { return nil }
        return "\(bytes / 1024) KB"
    }
}

// ── Share sheet ───────────────────────────────────────────────────────────────

struct ShareSheet: UIViewControllerRepresentable {
    let url: URL
    func makeUIViewController(context: Context) -> UIActivityViewController {
        UIActivityViewController(activityItems: [url], applicationActivities: nil)
    }
    func updateUIViewController(_ vc: UIActivityViewController, context: Context) {}
}
