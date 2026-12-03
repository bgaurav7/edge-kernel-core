import SwiftUI

private extension String {
    func toDisplayTitle() -> String {
        split(whereSeparator: { $0 == "_" || $0 == "-" })
            .map { $0.prefix(1).uppercased() + $0.dropFirst() }
            .joined(separator: " ")
    }
}

@MainActor
class FlowStatusViewModel: ObservableObject {

    struct StepRowState: Identifiable {
        let id = UUID()
        var result: StepResult? = nil
        var status: StepStatus = .waiting
        var expanded: Bool = false

        enum StepStatus { case waiting, running, passed, failed }
    }

    @Published var flowName: String = ""
    @Published var loadedFlows: [Flow] = []
    @Published var stepRows: [StepRowState] = []
    @Published var elapsedMs: Double = 0
    @Published var complete: Bool = false
    @Published var reportReady: Bool = false

    private let flowFiles: [String]
    private let config: ResolvedConfig
    private let runner = FlowRunner()
    private var startTime: Date = .init()
    private var elapsedTimer: Task<Void, Never>?

    init(flowFiles: [String], config: ResolvedConfig) {
        self.flowFiles = flowFiles
        self.config = config
        startRun()
    }

    private func startRun() {
        startTime = Date()
        elapsedTimer = Task { @MainActor [weak self] in
            guard let self else { return }
            while !self.complete {
                try? await Task.sleep(for: .milliseconds(100))
                self.elapsedMs = Date().timeIntervalSince(self.startTime) * 1000
            }
        }

        Task { [weak self] in
            guard let self else { return }
            for await result in self.runner.statusStream {
                self.updateStep(result)
            }
        }

        Task { [weak self] in
            guard let self else { return }

            // Load flows from bundle
            var flows: [Flow] = []
            for file in self.flowFiles {
                if let flow = try? await FlowLoader.load(file) {
                    flows.append(flow)
                }
            }
            self.loadedFlows = flows
            self.flowName = flows.isEmpty ? "Running…" : flows.map { $0.flow.toDisplayTitle() }.joined(separator: ", ")
            self.stepRows = Self.buildInitialRows(flows)

            // Run flows
            var reports: [FlowReport] = []
            for flow in flows {
                let ctx = FlowContext(config: self.config)
                let r = await self.runner.run(flow: flow, ctx: ctx)
                reports.append(r)
            }

            let lastCtx = FlowContext(config: self.config)
            let combined = FlowReport(
                flowName: self.flowFiles.joined(separator: ", "),
                tag:      flows.first?.tag ?? "auto",
                results:  reports.flatMap { $0.results },
                startMs:  reports.first?.startMs ?? 0,
                stopMs:   reports.last?.stopMs   ?? 0
            )
            let timestamped = AppSettings.shared.timestampedReports
            try? CtrfExporter.write(combined, ctx: lastCtx, timestamped: timestamped)
            self.reportReady = true
            self.complete = true
            self.elapsedTimer?.cancel()
        }
    }

    private static func buildInitialRows(_ flows: [Flow]) -> [StepRowState] {
        let allSteps = flows.flatMap { $0.steps ?? [] }
        return allSteps.enumerated().map { i, _ in
            StepRowState(status: i == 0 ? .running : .waiting, expanded: i == 0)
        }
    }

    private func updateStep(_ result: StepResult) {
        guard let idx = stepRows.firstIndex(where: {
            $0.status == .running || $0.status == .waiting
        }) else { return }

        stepRows[idx].result = result
        stepRows[idx].status = result.passed ? .passed : .failed
        stepRows[idx].expanded = false

        let next = idx + 1
        if next < stepRows.count && result.passed {
            stepRows[next].status = .running
            stepRows[next].expanded = true
        }
    }

    func toggleExpand(_ id: UUID) {
        guard let idx = stepRows.firstIndex(where: { $0.id == id }) else { return }
        stepRows[idx].expanded.toggle()
    }

    var passedCount: Int  { stepRows.filter { $0.status == .passed }.count }
    var failedCount: Int  { stepRows.filter { $0.status == .failed }.count }
    var pendingCount: Int { stepRows.filter { $0.status == .waiting }.count }
    var progressFraction: Double {
        guard !stepRows.isEmpty else { return 0 }
        let done = stepRows.filter { $0.status == .passed || $0.status == .failed }.count
        return Double(done) / Double(stepRows.count)
    }
}

struct FlowStatusScreen: View {
    let flowFiles: [String]
    let config: ResolvedConfig

    @StateObject private var vm: FlowStatusViewModel

    init(flowFiles: [String], config: ResolvedConfig) {
        self.flowFiles = flowFiles
        self.config = config
        _vm = StateObject(wrappedValue: FlowStatusViewModel(flowFiles: flowFiles, config: config))
    }

    var body: some View {
        ScrollView {
            LazyVStack(spacing: 8) {
                // Progress
                VStack(spacing: 4) {
                    ProgressView(value: vm.progressFraction)
                    HStack {
                        Text("\(Int(vm.progressFraction * 100))%").font(.caption)
                        Spacer()
                        Text(String(format: "%.1fs", vm.elapsedMs / 1000)).font(.caption)
                    }
                }
                .padding(.horizontal)

                // Summary chips
                HStack(spacing: 8) {
                    StatusChip("\(vm.passedCount) passed",  color: Color(red: 0.39, green: 0.60, blue: 0.13))
                    StatusChip("\(vm.failedCount) failed",  color: Color(red: 0.89, green: 0.29, blue: 0.29))
                    StatusChip("\(vm.pendingCount) pending", color: .gray)
                    Spacer()
                }
                .padding(.horizontal)

                // Step rows
                ForEach($vm.stepRows) { $row in
                    FlowStepRowView(
                        row: $row,
                        stepDef: stepDef(for: row),
                        onTap: { vm.toggleExpand(row.id) }
                    )
                    .padding(.horizontal)
                }
            }
            .padding(.vertical)
        }
        .navigationTitle(vm.flowName.isEmpty ? "Running…" : vm.flowName)
        .navigationBarTitleDisplayMode(.inline)
        .navigationDestination(isPresented: Binding(
            get: { vm.complete && vm.reportReady },
            set: { _ in }
        )) {
            ReportScreen()
        }
    }

    private func stepDef(for row: FlowStatusViewModel.StepRowState) -> StepDef? {
        let allSteps = vm.loadedFlows.flatMap { $0.steps ?? [] }
        guard let idx = vm.stepRows.firstIndex(where: { $0.id == row.id }) else { return nil }
        return allSteps.indices.contains(idx) ? allSteps[idx] : nil
    }
}

// ── Flow step row ──────────────────────────────────────────────────────────

struct FlowStepRowView: View {
    @Binding var row: FlowStatusViewModel.StepRowState
    let stepDef: StepDef?
    let onTap: () -> Void

    var body: some View {
        let borderColor: Color = switch row.status {
        case .passed:  Color(red: 0.39, green: 0.60, blue: 0.13)
        case .failed:  Color(red: 0.89, green: 0.29, blue: 0.29)
        case .running: .accentColor
        case .waiting: Color(.separator)
        }

        VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 8) {
                statusIcon
                VStack(alignment: .leading, spacing: 1) {
                    Text(stepDef?.step.components(separatedBy: ".").last ?? "step")
                        .font(.subheadline).fontWeight(.medium)
                    Text(stepDef?.step ?? "").font(.caption).monospaced().foregroundStyle(.secondary)
                }
                Spacer()
                if let r = row.result {
                    Text("\(Int(r.durationMs))ms").font(.caption).monospaced().foregroundStyle(.secondary)
                }
            }
            .padding(.horizontal, 12)
            .padding(.vertical, 8)

            if row.expanded {
                Divider()
                StepDetailView(result: row.result)
                    .padding(12)
                    .background(Color(.secondarySystemGroupedBackground).opacity(0.4))
            }
        }
        .opacity(row.status == .waiting ? 0.5 : 1)
        .background(Color(.systemBackground))
        .clipShape(RoundedRectangle(cornerRadius: 6))
        .overlay(RoundedRectangle(cornerRadius: 6).stroke(borderColor, lineWidth: 0.5))
        .onTapGesture { if row.status != .waiting { onTap() } }
    }

    @ViewBuilder private var statusIcon: some View {
        switch row.status {
        case .passed:
            Image(systemName: "checkmark.circle.fill")
                .foregroundStyle(Color(red: 0.39, green: 0.60, blue: 0.13))
        case .failed:
            Image(systemName: "xmark.circle.fill")
                .foregroundStyle(Color(red: 0.89, green: 0.29, blue: 0.29))
        case .running:
            ProgressView().scaleEffect(0.7)
        case .waiting:
            Circle().fill(Color.gray.opacity(0.3)).frame(width: 16, height: 16)
        }
    }
}

// ── Step detail ────────────────────────────────────────────────────────────

struct StepDetailView: View {
    let result: StepResult?

    var body: some View {
        if let result {
            VStack(alignment: .leading, spacing: 4) {
                if !result.metadata.isEmpty {
                    let pairs = Array(result.metadata)
                    ForEach(0..<pairs.count, id: \.self) { i in
                        let pair = pairs[i]
                        HStack(alignment: .top) {
                            Text(pair.key.uppercased())
                                .font(.caption).foregroundStyle(.secondary)
                                .frame(width: 80, alignment: .leading)
                            Text("\(pair.value)")
                                .font(.caption).monospaced()
                        }
                    }
                }
                if let err = result.error {
                    Text(err).font(.caption).foregroundStyle(.red)
                }
            }
        } else {
            Text("Running…").font(.caption).foregroundStyle(Color.accentColor)
        }
    }
}

// ── Status chip ────────────────────────────────────────────────────────────

struct StatusChip: View {
    let label: String
    let color: Color
    init(_ label: String, color: Color) { self.label = label; self.color = color }

    var body: some View {
        Text(label)
            .font(.caption).fontWeight(.medium)
            .padding(.horizontal, 8).padding(.vertical, 4)
            .background(color.opacity(0.12))
            .foregroundStyle(color)
            .clipShape(RoundedRectangle(cornerRadius: 6))
    }
}
