import SwiftUI

@MainActor
class MainViewModel: ObservableObject {

    struct TestRowState: Identifiable {
        var id: String { test.id }
        let test: any BaseTest
        var expanded: Bool = false
        var checked: Bool = true
        var selectedOptions: [String: String] = [:]
        var preflight: PreflightResult = .idle
    }

    enum AppMode { case manual, run }

    @Published var mode: AppMode = .manual
    @Published var rows: [TestRowState] = TestRegistry.all.map { TestRowState(test: $0) }
    @Published var benchIterations: Int = 10
    @Published var benchWarmup: Int = 2

    var checkedCount: Int { rows.filter { $0.checked }.count }
    var allReady: Bool {
        rows.filter { $0.checked }.allSatisfy {
            if case .ready = $0.preflight { return true }
            return false
        }
    }

    func setMode(_ m: AppMode) {
        mode = m
        if m == .run { triggerPreflightForAllChecked() }
    }

    func toggleExpand(_ id: String) {
        guard let idx = rows.firstIndex(where: { $0.id == id }) else { return }
        rows[idx].expanded.toggle()
        if rows[idx].expanded { triggerPreflight(for: rows[idx].test) }
    }

    func toggleChecked(_ id: String) {
        guard let idx = rows.firstIndex(where: { $0.id == id }) else { return }
        rows[idx].checked.toggle()
        if mode == .run, rows[idx].checked {
            triggerPreflight(for: rows[idx].test)
        }
    }

    func setOption(_ id: String, key: String, value: String) {
        guard let idx = rows.firstIndex(where: { $0.id == id }) else { return }
        rows[idx].selectedOptions[key] = value
    }

    func resolvedConfig(for id: String) -> ResolvedConfig {
        let row = rows.first { $0.id == id }
        return ResolvedConfig(
            model:   row?.selectedOptions["model"]   ?? "default",
            backend: row?.selectedOptions["backend"] ?? "cpu"
        )
    }

    private func triggerPreflightForAllChecked() {
        rows.filter { $0.checked }.forEach { triggerPreflight(for: $0.test) }
    }

    private func triggerPreflight(for test: any BaseTest) {
        guard let idx = rows.firstIndex(where: { $0.id == test.id }) else { return }
        rows[idx].preflight = .checking("Checking…")
        Task {
            let config = resolvedConfig(for: test.id)
            let result = await test.preflight(config: config) { [weak self] progress in
                Task { @MainActor [weak self] in
                    guard let self,
                          let i = self.rows.firstIndex(where: { $0.id == test.id }) else { return }
                    self.rows[i].preflight = progress
                }
            }
            if let i = rows.firstIndex(where: { $0.id == test.id }) {
                rows[i].preflight = result
            }
        }
    }
}
