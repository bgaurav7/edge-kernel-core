@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import QuartzCore
import SwiftUI

// MARK: - ViewModel

final class ModelLifecycleViewModel: ObservableObject, @unchecked Sendable {
    @Published var loaded       = false
    @Published var busy         = false
    @Published var status       = ""
    @Published var loadTimeMs:   Double? = nil
    @Published var warmUpTimeMs: Double? = nil

    let config: ResolvedConfig
    private var engineKey: String?

    init(config: ResolvedConfig) { self.config = config }

    var relativePath: String {
        config.model == "default"
            ? ModelCatalog.gemma4_2b.relativePath
            : config.model
    }

    func load() {
        busy   = true
        status = "Loading model…"
        let path    = ModelPathResolver.resolve(relativePath)
        let backend = config.backend
        let key     = EngineHolder.shared.keyFor(path: path, backend: backend)
        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }
            let t0 = CACurrentMediaTime()
            _ = EngineHolder.shared.load(path: path, backend: backend)
            let ms = (CACurrentMediaTime() - t0) * 1_000
            await MainActor.run {
                self.engineKey  = key
                self.loadTimeMs = ms
                self.loaded     = true
                self.busy       = false
                self.status     = "Loaded in \(Int(ms)) ms"
            }
        }
    }

    func warmUp() {
        guard let key = engineKey else { return }
        busy   = true
        status = "Running warm-up inference…"
        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }
            guard let engine = EngineHolder.shared.get(key: key) else {
                await MainActor.run {
                    self.status = "Engine not found"
                    self.busy   = false
                }
                return
            }
            let part    = ContentPart(type: .text, text: "Hi", metadata: [:])
            let message = ChatMessage(role: .user, parts: [part], toolResults: [], metadata: [:])
            let exec    = ExecutionSettings(
                temperature:         0.1,
                maxTokens:           4,
                topP:                1.0,
                stopSequences:       [],
                candidateCount:      1,
                tools:               [],
                toolChoice:          nil,
                constrainedDecoding: nil
            )
            let t0 = CACurrentMediaTime()
            _ = engine.runCompletion(history: [message], settings: exec)
            let ms = (CACurrentMediaTime() - t0) * 1_000
            await MainActor.run {
                self.warmUpTimeMs = ms
                self.busy         = false
                self.status       = "Warm-up done in \(Int(ms)) ms"
            }
        }
    }

    func unload() {
        guard let key = engineKey else { return }
        busy   = true
        status = "Unloading…"
        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }
            EngineHolder.shared.unload(key: key)
            await MainActor.run {
                self.engineKey    = nil
                self.loaded       = false
                self.loadTimeMs   = nil
                self.warmUpTimeMs = nil
                self.busy         = false
                self.status       = "Unloaded"
            }
        }
    }
}

// MARK: - Screen

struct ModelLifecycleScreen: View {
    @StateObject private var vm: ModelLifecycleViewModel

    init(config: ResolvedConfig) {
        _vm = StateObject(wrappedValue: ModelLifecycleViewModel(config: config))
    }

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 14) {
                InfoRow(label: "Model",   value: vm.relativePath)
                InfoRow(label: "Backend", value: vm.config.backend)
                StateIndicator(loaded: vm.loaded)
                if let ms = vm.loadTimeMs   { InfoRow(label: "Load time", value: "\(Int(ms)) ms") }
                if let ms = vm.warmUpTimeMs { InfoRow(label: "Warm-up",   value: "\(Int(ms)) ms") }

                Divider()

                HStack(spacing: 10) {
                    Button("Load")    { vm.load()   }
                        .buttonStyle(.borderedProminent)
                        .disabled(vm.busy || vm.loaded)
                    Button("Warm Up") { vm.warmUp() }
                        .buttonStyle(.bordered)
                        .disabled(vm.busy || !vm.loaded)
                    Button("Unload")  { vm.unload() }
                        .buttonStyle(.bordered)
                        .tint(.red)
                        .disabled(vm.busy || !vm.loaded)
                }

                if vm.busy {
                    HStack(spacing: 8) {
                        ProgressView()
                        Text(vm.status).font(.caption).foregroundStyle(.secondary)
                    }
                } else if !vm.status.isEmpty {
                    Text(vm.status).font(.caption).foregroundStyle(.secondary)
                }
            }
            .padding()
        }
        .navigationTitle("Model Lifecycle")
    }
}

// MARK: - Helpers

private struct InfoRow: View {
    let label: String
    let value: String
    var valueColor: Color = .primary

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(label.uppercased())
                .font(.caption).foregroundStyle(.secondary)
            Text(value)
                .font(.body).monospaced().foregroundStyle(valueColor)
        }
    }
}

private struct StateIndicator: View {
    let loaded: Bool

    var body: some View {
        Text(loaded ? "LOADED" : "UNLOADED")
            .font(.caption).fontWeight(.medium)
            .padding(.horizontal, 10).padding(.vertical, 4)
            .background(loaded ? Color(red: 0.88, green: 0.96, blue: 0.93) : Color(.secondarySystemGroupedBackground))
            .foregroundStyle(loaded ? Color(red: 0.03, green: 0.31, blue: 0.25) : Color.secondary)
            .clipShape(RoundedRectangle(cornerRadius: 6))
    }
}
