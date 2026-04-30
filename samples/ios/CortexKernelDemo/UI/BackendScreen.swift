@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import QuartzCore
import SwiftUI

// MARK: - ViewModel

final class BackendViewModel: ObservableObject, @unchecked Sendable {
    @Published var isRunning      = false
    @Published var status         = ""
    @Published var errorMessage: String? = nil
    @Published var results: [BackendResult] = []

    let config: ResolvedConfig
    let deviceInfo: [String: String]

    init(config: ResolvedConfig) {
        self.config     = config
        self.deviceInfo = DeviceInfo.toMap()
    }

    func runBackend(_ backend: String, prompt: String) {
        isRunning = true
        status    = "Loading \(backend) engine…"
        let cfg   = config
        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }
            let relativePath = cfg.model == "default"
                ? "litertlm/gemma-4-E2B-it.litertlm"
                : cfg.model
            let path = ModelPathResolver.resolve(relativePath)
            let key  = EngineHolder.shared.keyFor(path: path, backend: backend)

            let engine: LiteRtLmChatCompletion
            do {
                engine = EngineHolder.shared.load(path: path, backend: backend)
            } catch {
                let r = BackendResult(backend: backend, available: false, error: error.localizedDescription)
                await self.append(r)
                return
            }

            await MainActor.run { self.status = "Running inference on \(backend)…" }

            let userPart = ContentPart(type: .text, text: prompt, metadata: [:])
            let messages = [ChatMessage(role: .user, parts: [userPart], toolResults: [], metadata: [:])]
            let exec = ExecutionSettings(
                temperature: cfg.temperature, maxTokens: Int32(cfg.maxTokens),
                topP: 1.0, stopSequences: [], candidateCount: 1,
                tools: [], toolChoice: nil, constrainedDecoding: nil
            )

            var firstChunkMs = -1.0
            var tokenCount   = 0
            let t0 = CACurrentMediaTime()

            do {
                try await runStreamingAsync(engine: engine, history: messages, settings: exec) { chunk in
                    let nowMs = (CACurrentMediaTime() - t0) * 1_000
                    if firstChunkMs < 0 { firstChunkMs = nowMs }
                    tokenCount += 1
                }
            } catch {
                EngineHolder.shared.unload(key: key)
                let r = BackendResult(backend: backend, available: true, error: error.localizedDescription)
                await self.append(r)
                return
            }

            EngineHolder.shared.unload(key: key)

            let totalMs      = (CACurrentMediaTime() - t0) * 1_000
            let decodeMs     = totalMs - max(0, firstChunkMs)
            let tokensPerSec = decodeMs > 0 ? Double(tokenCount) * 1_000 / decodeMs : 0.0
            let r = BackendResult(
                backend: backend, available: true,
                ttftMs: firstChunkMs, totalMs: totalMs,
                tokenCount: tokenCount, tokensPerSec: tokensPerSec
            )
            await self.append(r)
            await MainActor.run {
                self.isRunning = false
                self.status    = ""
            }
        }
    }

    func runAll(prompt: String) {
        results      = []
        isRunning    = true
        errorMessage = nil
        let backends = ["cpu", "gpu", "npu", "auto"]
        let cfg      = config
        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }
            for backend in backends {
                await MainActor.run { self.status = "Testing \(backend)…" }
                let relativePath = cfg.model == "default"
                    ? "litertlm/gemma-4-E2B-it.litertlm"
                    : cfg.model
                let path = ModelPathResolver.resolve(relativePath)
                let key  = EngineHolder.shared.keyFor(path: path, backend: backend)

                let engine: LiteRtLmChatCompletion
                do {
                    engine = EngineHolder.shared.load(path: path, backend: backend)
                } catch {
                    await self.append(BackendResult(backend: backend, available: false, error: error.localizedDescription))
                    continue
                }

                let userPart = ContentPart(type: .text, text: prompt, metadata: [:])
                let msgs = [ChatMessage(role: .user, parts: [userPart], toolResults: [], metadata: [:])]
                let exec = ExecutionSettings(
                    temperature: cfg.temperature, maxTokens: Int32(cfg.maxTokens),
                    topP: 1.0, stopSequences: [], candidateCount: 1,
                    tools: [], toolChoice: nil, constrainedDecoding: nil
                )

                var firstChunkMs = -1.0
                var tokenCount   = 0
                let t0 = CACurrentMediaTime()
                do {
                    try await runStreamingAsync(engine: engine, history: msgs, settings: exec) { chunk in
                        let nowMs = (CACurrentMediaTime() - t0) * 1_000
                        if firstChunkMs < 0 { firstChunkMs = nowMs }
                        tokenCount += 1
                    }
                } catch {
                    EngineHolder.shared.unload(key: key)
                    await self.append(BackendResult(backend: backend, available: true, error: error.localizedDescription))
                    continue
                }
                EngineHolder.shared.unload(key: key)

                let totalMs  = (CACurrentMediaTime() - t0) * 1_000
                let decodeMs = totalMs - max(0, firstChunkMs)
                let tps      = decodeMs > 0 ? Double(tokenCount) * 1_000 / decodeMs : 0.0
                await self.append(BackendResult(backend: backend, available: true,
                    ttftMs: firstChunkMs, totalMs: totalMs, tokenCount: tokenCount, tokensPerSec: tps))
            }
            await MainActor.run {
                self.isRunning = false
                self.status    = ""
            }
        }
    }

    @MainActor
    private func append(_ result: BackendResult) {
        results.removeAll { $0.backend == result.backend }
        results.append(result)
        results.sort { $0.backend < $1.backend }
    }
}

// MARK: - BackendResult

struct BackendResult: Identifiable {
    let id        = UUID()
    let backend: String
    let available: Bool
    var ttftMs       = 0.0
    var totalMs      = 0.0
    var tokenCount   = 0
    var tokensPerSec = 0.0
    var error: String?
}

// MARK: - View

struct BackendScreen: View {
    @StateObject private var vm: BackendViewModel
    @State private var prompt = "Say hello in one sentence."

    init(config: ResolvedConfig) {
        _vm = StateObject(wrappedValue: BackendViewModel(config: config))
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            deviceInfoSection
            Divider()
            promptField
            statusRow
            resultsSection
            actionButtons
        }
        .padding()
    }

    private var deviceInfoSection: some View {
        VStack(alignment: .leading, spacing: 2) {
            Text("Device: \(vm.deviceInfo["model"] ?? "unknown")")
                .font(.caption).foregroundColor(.secondary)
            Text("Chip: \(vm.deviceInfo["chip_family"] ?? "unknown")")
                .font(.caption).foregroundColor(.secondary)
        }
    }

    private var promptField: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text("Inference Prompt").font(.caption).foregroundColor(.secondary)
            TextEditor(text: $prompt)
                .frame(height: 70)
                .overlay(RoundedRectangle(cornerRadius: 8).stroke(Color.secondary.opacity(0.3)))
                .disabled(vm.isRunning)
        }
    }

    @ViewBuilder
    private var statusRow: some View {
        if !vm.status.isEmpty {
            HStack(spacing: 8) {
                if vm.isRunning { ProgressView().scaleEffect(0.7) }
                Text(vm.status).font(.caption).foregroundColor(.secondary)
            }
        }
        if let err = vm.errorMessage {
            Text(err).font(.caption).foregroundColor(.red)
        }
    }

    private var resultsSection: some View {
        ScrollView {
            VStack(spacing: 8) {
                if vm.results.isEmpty {
                    Text("Tap a button to test a backend")
                        .font(.caption).foregroundColor(.secondary)
                        .frame(maxWidth: .infinity, alignment: .center)
                        .padding()
                } else {
                    ForEach(vm.results) { r in BackendResultRow(result: r) }
                }
            }
        }
        .frame(maxWidth: .infinity)
        .overlay(RoundedRectangle(cornerRadius: 8).stroke(Color.secondary.opacity(0.3)))
        .frame(minHeight: 100)
    }

    private var actionButtons: some View {
        VStack(spacing: 8) {
            HStack(spacing: 8) {
                ForEach(["cpu", "gpu", "npu", "auto"], id: \.self) { backend in
                    Button(backend.uppercased()) {
                        vm.runBackend(backend, prompt: prompt)
                    }
                    .buttonStyle(.bordered)
                    .disabled(vm.isRunning)
                    .frame(maxWidth: .infinity)
                }
            }
            Button("Compare All Backends") {
                vm.runAll(prompt: prompt)
            }
            .buttonStyle(.borderedProminent)
            .disabled(vm.isRunning)
            .frame(maxWidth: .infinity)
        }
    }
}

// MARK: - BackendResultRow

private struct BackendResultRow: View {
    let result: BackendResult

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(result.backend.uppercased())
                .font(.caption.weight(.bold))
                .foregroundColor(result.available && result.error == nil ? .primary : .red)
            if !result.available {
                Text("Not available").font(.caption).foregroundColor(.red)
            } else if let err = result.error {
                Text("Error: \(err)").font(.caption).foregroundColor(.red)
            } else {
                HStack(spacing: 12) {
                    MetricPill(label: "TTFT",   value: "\(Int(result.ttftMs))ms")
                    MetricPill(label: "Total",  value: "\(Int(result.totalMs))ms")
                    MetricPill(label: "Tokens", value: "\(result.tokenCount)")
                    MetricPill(label: "Tok/s",  value: String(format: "%.1f", result.tokensPerSec))
                }
            }
        }
        .padding(10)
        .frame(maxWidth: .infinity, alignment: .leading)
        .overlay(RoundedRectangle(cornerRadius: 8).stroke(
            result.available && result.error == nil ? Color.accentColor.opacity(0.5) : Color.red.opacity(0.5)
        ))
    }
}

private struct MetricPill: View {
    let label: String
    let value: String

    var body: some View {
        VStack(spacing: 1) {
            Text(label).font(.system(size: 9)).foregroundColor(.secondary)
            Text(value).font(.system(.caption, design: .monospaced).weight(.medium))
        }
    }
}
