import SwiftUI

// ── Navigation destinations ────────────────────────────────────────────────

struct ManualDestination: Hashable {
    let testId: String
    let config: ResolvedConfig

    func hash(into hasher: inout Hasher) {
        hasher.combine(testId)
        hasher.combine(config.model)
        hasher.combine(config.backend)
    }

    static func == (lhs: ManualDestination, rhs: ManualDestination) -> Bool {
        lhs.testId == rhs.testId &&
        lhs.config.model == rhs.config.model &&
        lhs.config.backend == rhs.config.backend
    }
}

struct RunDestination: Hashable {
    let flowFiles: [String]
    let config: ResolvedConfig

    func hash(into hasher: inout Hasher) {
        hasher.combine(flowFiles)
        hasher.combine(config.model)
    }

    static func == (lhs: RunDestination, rhs: RunDestination) -> Bool {
        lhs.flowFiles == rhs.flowFiles && lhs.config.model == rhs.config.model
    }
}

// ── Main screen ────────────────────────────────────────────────────────────

struct MainScreen: View {

    @StateObject private var vm = MainViewModel()
    @State private var navigationPath = NavigationPath()

    var body: some View {
        NavigationStack(path: $navigationPath) {
            ScrollView {
                LazyVStack(alignment: .leading, spacing: 0) {
                    VStack(spacing: 8) {
                        ModeToggleView(mode: $vm.mode)
                        if vm.mode == .run {
                            BenchOptionsView(
                                iterations: $vm.benchIterations,
                                warmup: $vm.benchWarmup
                            )
                        }
                    }
                    .padding(.horizontal, 16)
                    .padding(.vertical, 12)

                    Text("TESTS")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                        .padding(.horizontal, 16)
                        .padding(.top, 4)
                        .padding(.bottom, 6)

                    if vm.rows.isEmpty {
                        Text("No tests registered yet")
                            .foregroundStyle(.secondary)
                            .frame(maxWidth: .infinity)
                            .padding(.vertical, 32)
                    } else {
                        ForEach($vm.rows) { $row in
                            TestRowView(
                                row: $row,
                                mode: vm.mode,
                                onToggleExpand: { vm.toggleExpand(row.id) },
                                onToggleCheck: { vm.toggleChecked(row.id) },
                                onSetOption: { key, val in vm.setOption(row.id, key: key, value: val) },
                                onRun: {
                                    let config = vm.resolvedConfig(for: row.id)
                                    if vm.mode == .manual {
                                        navigationPath.append(ManualDestination(testId: row.id, config: config))
                                    } else {
                                        navigationPath.append(RunDestination(flowFiles: row.test.flowFiles(), config: config))
                                    }
                                }
                            )
                            .padding(.horizontal, 16)
                            .padding(.vertical, 4)
                        }
                    }
                }
            }
            .background(Color(.systemGroupedBackground))
            .navigationTitle("CortexKernel Bench")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .principal) {
                    HStack(spacing: 8) {
                        Image("Logo")
                            .resizable()
                            .scaledToFit()
                            .frame(width: 24, height: 24)
                            .foregroundStyle(Color.accentColor)
                        Text("CortexKernel Bench")
                            .font(.headline)
                    }
                }
            }
            .safeAreaInset(edge: .bottom) {
                if vm.mode == .run {
                    VStack(spacing: 0) {
                        Divider()
                        Button {
                            let flowFiles = vm.rows.filter { $0.checked }.flatMap { $0.test.flowFiles() }
                            let config = vm.rows.first { $0.checked }
                                .map { vm.resolvedConfig(for: $0.id) }
                                ?? ResolvedConfig(model: "default")
                            navigationPath.append(RunDestination(flowFiles: flowFiles, config: config))
                        } label: {
                            Text("Run \(vm.checkedCount) flow\(vm.checkedCount == 1 ? "" : "s")")
                                .frame(maxWidth: .infinity)
                        }
                        .buttonStyle(.borderedProminent)
                        .disabled(!vm.allReady || vm.checkedCount == 0)
                        .padding(.horizontal, 16)
                        .padding(.vertical, 12)
                    }
                    .background(Color(.systemBackground))
                }
            }
            .navigationDestination(for: ManualDestination.self) { dest in
                if let test = TestRegistry.find(dest.testId) {
                    test.manualScreen(config: dest.config)
                }
            }
            .navigationDestination(for: RunDestination.self) { dest in
                FlowStatusScreen(flowFiles: dest.flowFiles, config: dest.config)
            }
        }
    }
}

// ── Mode toggle ────────────────────────────────────────────────────────────

struct ModeToggleView: View {
    @Binding var mode: MainViewModel.AppMode

    var body: some View {
        HStack(spacing: 0) {
            ForEach([MainViewModel.AppMode.manual, .run], id: \.self) { m in
                Button {
                    mode = m
                } label: {
                    Text(m == .manual ? "Manual" : "Run")
                        .font(.subheadline)
                        .fontWeight(mode == m ? .medium : .regular)
                        .frame(maxWidth: .infinity)
                        .padding(.vertical, 8)
                        .background(mode == m ? Color(.systemBackground) : Color.clear)
                }
                .buttonStyle(.plain)
                .foregroundStyle(mode == m ? .primary : .secondary)
            }
        }
        .background(Color(.secondarySystemGroupedBackground))
        .clipShape(RoundedRectangle(cornerRadius: 6))
        .overlay(RoundedRectangle(cornerRadius: 6).stroke(Color(.separator), lineWidth: 0.5))
    }
}

// ── Bench options ──────────────────────────────────────────────────────────

struct BenchOptionsView: View {
    @Binding var iterations: Int
    @Binding var warmup: Int

    private let iterChoices = [1, 5, 10, 20, 50]
    private let warmupChoices = [0, 1, 2, 5]

    var body: some View {
        HStack {
            Text("Iterations").font(.subheadline)
            Spacer()
            Picker("Iterations", selection: $iterations) {
                ForEach(iterChoices, id: \.self) { Text("\($0)").tag($0) }
            }
            .pickerStyle(.menu)
            Text("Warmup").font(.subheadline)
            Picker("Warmup", selection: $warmup) {
                ForEach(warmupChoices, id: \.self) { Text("\($0)").tag($0) }
            }
            .pickerStyle(.menu)
        }
    }
}

// ── Test row ───────────────────────────────────────────────────────────────

struct TestRowView: View {
    @Binding var row: MainViewModel.TestRowState
    let mode: MainViewModel.AppMode
    let onToggleExpand: () -> Void
    let onToggleCheck: () -> Void
    let onSetOption: (String, String) -> Void
    let onRun: () -> Void

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            // Header
            HStack {
                if mode == .run {
                    Button { onToggleCheck() } label: {
                        Image(systemName: row.checked ? "checkmark.square.fill" : "square")
                            .foregroundStyle(row.checked ? Color.accentColor : Color.secondary)
                    }
                    .buttonStyle(.plain)
                }
                VStack(alignment: .leading, spacing: 2) {
                    Text(row.test.name).font(.subheadline).fontWeight(.medium)
                    Text(row.test.description).font(.caption).foregroundStyle(.secondary)
                    HStack(spacing: 4) {
                        ForEach(row.test.tags, id: \.rawValue) { TestTagBadge(tag: $0) }
                    }
                }
                Spacer()
                Image(systemName: row.expanded ? "chevron.up" : "chevron.right")
                    .foregroundStyle(.secondary).font(.caption)
            }
            .padding(.horizontal, 12)
            .padding(.vertical, 10)
            .contentShape(Rectangle())
            .onTapGesture { onToggleExpand() }

            // Expanded panel
            if row.expanded {
                Divider()
                VStack(alignment: .leading, spacing: 8) {
                    if mode == .run {
                        Text("FLOWS").font(.caption).foregroundStyle(.secondary)
                        ForEach(row.test.flowFiles(), id: \.self) { f in
                            Text(f).font(.caption).monospaced().foregroundStyle(.secondary)
                        }
                    } else if !row.test.options.isEmpty {
                        Text("OPTIONS").font(.caption).foregroundStyle(.secondary)
                        ForEach(row.test.options, id: \.key) { opt in
                            HStack {
                                Text(opt.label).font(.subheadline)
                                Spacer()
                                Picker(opt.label, selection: Binding(
                                    get: { row.selectedOptions[opt.key] ?? opt.defaultValue },
                                    set: { onSetOption(opt.key, $0) }
                                )) {
                                    ForEach(opt.choices, id: \.self) { Text($0).tag($0) }
                                }
                                .pickerStyle(.menu)
                            }
                        }
                    }
                    PreflightStatusView(status: row.preflight)
                    if mode == .manual {
                        Button { onRun() } label: {
                            Text("Run").frame(maxWidth: .infinity)
                        }
                        .buttonStyle(.borderedProminent)
                        .disabled({
                            if case .ready = row.preflight { return false }
                            return true
                        }())
                    }
                }
                .padding(12)
                .background(Color(.secondarySystemGroupedBackground).opacity(0.4))
            }
        }
        .background(Color(.systemBackground))
        .clipShape(RoundedRectangle(cornerRadius: 10, style: .continuous))
        .overlay(RoundedRectangle(cornerRadius: 10, style: .continuous).stroke(
            row.expanded
                ? (preflightIsError(row.preflight) ? Color.red : Color.accentColor)
                : Color(.separator),
            lineWidth: 0.5))
    }

    private func preflightIsError(_ p: PreflightResult) -> Bool {
        if case .error = p { return true }
        return false
    }
}

// ── Preflight status ───────────────────────────────────────────────────────

struct PreflightStatusView: View {
    let status: PreflightResult

    var body: some View {
        HStack(spacing: 6) {
            Circle().fill(dotColor).frame(width: 7, height: 7)
            Text(message).font(.caption).foregroundStyle(dotColor)
        }
        .padding(.horizontal, 8)
        .padding(.vertical, 6)
        .background(dotColor.opacity(0.08))
        .clipShape(RoundedRectangle(cornerRadius: 6))
    }

    private var dotColor: Color {
        switch status {
        case .idle:         return .gray
        case .checking:     return Color(red: 0.94, green: 0.62, blue: 0.15)
        case .ready:        return Color(red: 0.39, green: 0.60, blue: 0.13)
        case .error:        return Color(red: 0.89, green: 0.29, blue: 0.29)
        }
    }

    private var message: String {
        switch status {
        case .idle:             return "Ready to run"
        case .checking(let m):  return m
        case .ready:            return "All checks passed"
        case .error(let m):     return m
        }
    }
}

// ── Tag badge ──────────────────────────────────────────────────────────────

struct TestTagBadge: View {
    let tag: TestTag

    var body: some View {
        Text(tag.rawValue)
            .font(.system(size: 10, weight: .medium))
            .padding(.horizontal, 5).padding(.vertical, 2)
            .background(bg)
            .foregroundStyle(fg)
            .clipShape(RoundedRectangle(cornerRadius: 4))
    }

    private var bg: Color {
        switch tag {
        case .manual: return Color(red: 0.88, green: 0.96, blue: 0.93)
        case .auto:   return Color(red: 0.88, green: 0.93, blue: 1.0)
        case .bench:  return Color(red: 1.0, green: 0.68, blue: 0.85)
        }
    }

    private var fg: Color {
        switch tag {
        case .manual: return Color(red: 0.03, green: 0.31, blue: 0.25)
        case .auto:   return Color(red: 0.04, green: 0.22, blue: 0.47)
        case .bench:  return Color(red: 0.39, green: 0.22, blue: 0.02)
        }
    }
}

// ── AppMode Hashable conformance ────────────────────────────────────────────

extension MainViewModel.AppMode: Hashable {}
