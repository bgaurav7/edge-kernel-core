@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import QuartzCore
import SwiftUI

// MARK: - ViewModel

final class ConnectorViewModel: ObservableObject, @unchecked Sendable {
    @Published var response       = ""
    @Published var streaming      = true
    @Published var isLoading      = false
    @Published var isLoadingEngine = false
    @Published var engineStatus   = ""
    @Published var errorMessage: String? = nil
    @Published var ttftMs:        Double? = nil
    @Published var totalMs:       Double? = nil
    @Published var tokenCount:    Int     = 0
    @Published var tokensPerSec:  Double  = 0.0

    let config: ResolvedConfig
    private var chatHistory: [ChatMessage] = []
    private let engineKey: String
    private let modelPath: String

    init(config: ResolvedConfig) {
        self.config = config
        let relativePath = config.model == "default"
            ? ModelCatalog.gemma4E2b.relativePath
            : config.model
        let path = ModelPathResolver.resolve(relativePath)
        self.modelPath = path
        self.engineKey = EngineHolder.shared.keyFor(path: path, backend: config.backend)
    }

    func ensureEngineLoaded() {
        guard EngineHolder.shared.get(key: engineKey) == nil else { return }
        isLoadingEngine = true
        engineStatus    = "Loading model…"
        let path    = modelPath
        let backend = config.backend
        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }
            _ = EngineHolder.shared.load(path: path, backend: backend)
            await MainActor.run {
                self.isLoadingEngine = false
                self.engineStatus    = ""
            }
        }
    }

    func send(prompt: String) {
        guard let engine = EngineHolder.shared.get(key: engineKey) else {
            ensureEngineLoaded()
            return
        }
        errorMessage  = nil
        isLoading     = true
        response      = ""
        ttftMs        = nil
        totalMs       = nil
        tokenCount    = 0
        tokensPerSec  = 0.0

        let part    = ContentPart(type: .text, text: prompt, metadata: [:])
        let userMsg = ChatMessage(role: .user, parts: [part], toolResults: [], metadata: [:])
        chatHistory.append(userMsg)

        let exec = ExecutionSettings(
            temperature:         config.temperature,
            maxTokens:           Int32(config.maxTokens),
            topP:                1.0,
            stopSequences:       [],
            candidateCount:      1,
            tools:               [],
            toolChoice:          nil,
            constrainedDecoding: nil
        )
        let snapshot   = chatHistory
        let useStreaming = streaming

        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }
            do {
                let t0 = CACurrentMediaTime()
                var firstChunkSec = -1.0
                var finalText = ""

                if useStreaming {
                    var localTokens = 0
                    try await runStreamingAsync(
                        engine: engine,
                        history: snapshot,
                        settings: exec
                    ) { chunk in
                        let nowSec = CACurrentMediaTime()
                        if firstChunkSec < 0 { firstChunkSec = nowSec - t0 }
                        let text = chunk.text
                        let capturedTtft = firstChunkSec * 1_000
                        Task { @MainActor [weak self] in
                            guard let self else { return }
                            self.response    += text
                            self.tokenCount  += 1
                            self.ttftMs       = capturedTtft
                        }
                        finalText   += text
                        localTokens += 1
                    }
                    let totalSec = CACurrentMediaTime() - t0
                    let decSec   = totalSec - max(firstChunkSec, 0)
                    await MainActor.run { [weak self] in
                        guard let self else { return }
                        self.totalMs      = totalSec * 1_000
                        self.tokensPerSec = decSec > 0 ? Double(localTokens) / decSec : 0
                        self.isLoading    = false
                    }
                } else {
                    let result   = engine.runCompletion(history: snapshot, settings: exec)
                    let totalSec = CACurrentMediaTime() - t0
                    finalText    = result.text
                    await MainActor.run { [weak self] in
                        guard let self else { return }
                        self.response     = result.text
                        self.ttftMs       = totalSec * 1_000
                        self.totalMs      = totalSec * 1_000
                        self.tokenCount   = result.text.split(separator: " ").count
                        self.isLoading    = false
                    }
                }

                let assistPart = ContentPart(type: .text, text: finalText.trimmingCharacters(in: .whitespacesAndNewlines), metadata: [:])
                let assistMsg  = ChatMessage(role: .assistant, parts: [assistPart], toolResults: [], metadata: [:])
                await MainActor.run { [weak self] in self?.chatHistory.append(assistMsg) }

            } catch {
                await MainActor.run { [weak self] in
                    guard let self else { return }
                    self.errorMessage = "Error: \(error.localizedDescription)"
                    self.isLoading    = false
                }
            }
        }
    }

    func resetConversation() {
        chatHistory   = []
        response      = ""
        errorMessage  = nil
        ttftMs        = nil
        totalMs       = nil
        tokenCount    = 0
        tokensPerSec  = 0.0
    }
}

// MARK: - Screen

struct ConnectorScreen: View {
    @StateObject private var vm: ConnectorViewModel
    @State private var prompt = ""

    init(config: ResolvedConfig) {
        _vm = StateObject(wrappedValue: ConnectorViewModel(config: config))
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("AI Connector").font(.headline)

            if vm.isLoadingEngine {
                HStack(spacing: 8) {
                    ProgressView().controlSize(.small)
                    Text(vm.engineStatus).font(.caption).foregroundStyle(.secondary)
                }
            }

            Toggle("Streaming", isOn: $vm.streaming)
                .font(.subheadline)
                .disabled(vm.isLoading || vm.isLoadingEngine)

            ScrollView {
                Text(vm.response.isEmpty && !vm.isLoading
                     ? "Response will appear here"
                     : vm.response)
                    .font(.system(.caption, design: .monospaced))
                    .foregroundStyle(vm.response.isEmpty ? .secondary : .primary)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(8)
            }
            .frame(maxHeight: .infinity)
            .overlay(RoundedRectangle(cornerRadius: 6).strokeBorder(.quaternary, lineWidth: 0.5))

            if let err = vm.errorMessage {
                Text(err).font(.caption).foregroundStyle(.red)
            }

            if let ttft = vm.ttftMs {
                HStack(spacing: 10) {
                    MetricBadge(label: "TTFT",   value: "\(Int(ttft))ms")
                    if let total = vm.totalMs {
                        MetricBadge(label: "Total",  value: "\(Int(total))ms")
                    }
                    MetricBadge(label: "Tokens", value: "\(vm.tokenCount)")
                    MetricBadge(label: "Tok/s",  value: String(format: "%.1f", vm.tokensPerSec))
                }
            }

            TextEditor(text: $prompt)
                .font(.body)
                .frame(height: 72)
                .overlay(RoundedRectangle(cornerRadius: 6).strokeBorder(.quaternary, lineWidth: 0.5))
                .disabled(vm.isLoading)

            Button {
                let p = prompt.trimmingCharacters(in: .whitespacesAndNewlines)
                guard !p.isEmpty else { return }
                prompt = ""
                vm.send(prompt: p)
            } label: {
                HStack(spacing: 6) {
                    if vm.isLoading { ProgressView().controlSize(.small) }
                    Text(vm.isLoading ? "Generating…" : "Send")
                }
                .frame(maxWidth: .infinity)
            }
            .buttonStyle(.borderedProminent)
            .disabled(prompt.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty || vm.isLoading || vm.isLoadingEngine)

            Button("Clear / New conversation") { vm.resetConversation(); prompt = "" }
                .buttonStyle(.bordered)
                .frame(maxWidth: .infinity)
                .disabled(vm.isLoading)
        }
        .padding()
        .navigationTitle("AI Connector")
        .onAppear { vm.ensureEngineLoaded() }
    }
}

// MARK: - Helpers

private struct MetricBadge: View {
    let label: String
    let value: String

    var body: some View {
        VStack(spacing: 1) {
            Text(label).font(.caption2).foregroundStyle(.secondary)
            Text(value).font(.system(.caption, design: .monospaced)).fontWeight(.medium)
        }
        .padding(.horizontal, 8).padding(.vertical, 4)
        .overlay(RoundedRectangle(cornerRadius: 6).strokeBorder(.quaternary, lineWidth: 0.5))
    }
}
