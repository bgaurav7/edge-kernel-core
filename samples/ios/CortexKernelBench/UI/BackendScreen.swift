@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import QuartzCore
import SwiftUI

// MARK: - Models

struct BackendResult: Identifiable {
    let id             = UUID()
    let backend:       String
    let available:     Bool
    var ttftMs         = 0.0
    var totalMs        = 0.0
    var tokenCount     = 0
    var tokensPerSec   = 0.0
    var actualBackend  = ""
    var backendTier    = ""
    var contextWindow  = ""
    var supportsVision = false
    var supportsAudio  = false
    var hadImage       = false
    var hadAudio       = false
    var error:         String?
}

// MARK: - ViewModel

final class BackendViewModel: ObservableObject, @unchecked Sendable {
    @Published var isRunning = false
    @Published var status    = ""
    @Published var results:  [BackendResult] = []

    let config:     ResolvedConfig
    let deviceInfo: [String: String]
    let isSimulator: Bool
    let modelName:  String

    init(config: ResolvedConfig) {
        self.config      = config
        self.deviceInfo  = DeviceInfo.toMap()
        self.isSimulator = DeviceInfo.isSimulator
        let relativePath = config.model == "default"
            ? "litertlm/gemma-4-E2B-it.litertlm"
            : config.model
        self.modelName = (relativePath as NSString).lastPathComponent
    }

    private func modelPath(cfg: ResolvedConfig) -> String {
        let rel = cfg.model == "default" ? "litertlm/gemma-4-E2B-it.litertlm" : cfg.model
        return ModelPathResolver.resolve(rel)
    }

    func runBackend(_ backend: String, prompt: String, hasImage: Bool, hasAudio: Bool) {
        isRunning = true
        status    = "Loading \(backend) engine…"
        let cfg   = config
        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }
            let path = self.modelPath(cfg: cfg)
            let key  = EngineHolder.shared.keyForModalities(path: path, backend: backend,
                                                            vision: hasImage, audio: hasAudio)

            let engine = EngineHolder.shared.loadWithModalities(path: path, backend: backend,
                                                                vision: hasImage, audio: hasAudio)

            let attrs          = engine.fetchModelInfo().attributes
            let actualBackend  = attrs[MetadataKeys.accelerator] ?? backend
            let backendTier    = attrs[MetadataKeys.backendTier] ?? ""
            let contextWindow  = attrs[MetadataKeys.contextWindowTokens] ?? ""
            let supportsVision = attrs[MetadataKeys.supportsVision] == MetadataValues.valueTrue
            let supportsAudio  = attrs[MetadataKeys.supportsAudio] == MetadataValues.valueTrue

            await MainActor.run { self.status = "Running inference on \(backend)…" }

            // Build parts: image → audio → text (order matters for some models)
            var parts: [ContentPart] = []
            if hasImage, let url = ModelPathResolver.fixtureURL("sample_image", withExtension: "jpg") {
                parts.append(MediaContentParts.fromImageFile(url.path))
            }
            if hasAudio, let url = ModelPathResolver.fixtureURL("sample_audio", withExtension: "wav") {
                parts.append(MediaContentParts.fromAudioFile(url.path))
            }
            parts.append(ContentPart(type: .text, text: prompt))

            let messages = [ChatMessage(role: .user, parts: parts, toolResults: [], metadata: [:])]
            let exec = ExecutionSettings(
                temperature: cfg.temperature, maxTokens: Int32(cfg.maxTokens),
                topP: 1.0, stopSequences: [], candidateCount: 1,
                tools: [], toolChoice: nil, constrainedDecoding: nil
            )

            var firstChunkMs = -1.0
            var tokenCount   = 0
            let t0 = CACurrentMediaTime()

            do {
                try await runStreamingAsync(engine: engine, history: messages, settings: exec) { _ in
                    let nowMs = (CACurrentMediaTime() - t0) * 1_000
                    if firstChunkMs < 0 { firstChunkMs = nowMs }
                    tokenCount += 1
                }
            } catch {
                EngineHolder.shared.unload(key: key)
                var r = BackendResult(backend: backend, available: true, error: error.localizedDescription)
                r.actualBackend = actualBackend; r.backendTier = backendTier
                r.contextWindow = contextWindow
                r.supportsVision = supportsVision; r.supportsAudio = supportsAudio
                r.hadImage = hasImage; r.hadAudio = hasAudio
                await self.appendBackend(r)
                await MainActor.run { self.isRunning = false; self.status = "" }
                return
            }

            EngineHolder.shared.unload(key: key)

            let totalMs      = (CACurrentMediaTime() - t0) * 1_000
            let decodeMs     = totalMs - max(0, firstChunkMs)
            let tokensPerSec = decodeMs > 0 ? Double(tokenCount) * 1_000 / decodeMs : 0.0
            var r = BackendResult(
                backend: backend, available: true,
                ttftMs: firstChunkMs, totalMs: totalMs,
                tokenCount: tokenCount, tokensPerSec: tokensPerSec
            )
            r.actualBackend = actualBackend; r.backendTier = backendTier
            r.contextWindow = contextWindow
            r.supportsVision = supportsVision; r.supportsAudio = supportsAudio
            r.hadImage = hasImage; r.hadAudio = hasAudio
            await self.appendBackend(r)
            await MainActor.run { self.isRunning = false; self.status = "" }
        }
    }

    func runAll(prompt: String, hasImage: Bool, hasAudio: Bool) {
        results   = []
        isRunning = true
        let backends = isSimulator ? ["cpu"] : ["cpu", "gpu", "npu", "auto"]
        let cfg      = config
        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }
            for backend in backends {
                await MainActor.run { self.status = "Testing \(backend)…" }
                let path = self.modelPath(cfg: cfg)
                let key  = EngineHolder.shared.keyForModalities(path: path, backend: backend,
                                                                vision: hasImage, audio: hasAudio)

                let engine = EngineHolder.shared.loadWithModalities(path: path, backend: backend,
                                                                    vision: hasImage, audio: hasAudio)

                let attrs          = engine.fetchModelInfo().attributes
                let actualBackend  = attrs[MetadataKeys.accelerator] ?? backend
                let backendTier    = attrs[MetadataKeys.backendTier] ?? ""
                let contextWindow  = attrs[MetadataKeys.contextWindowTokens] ?? ""
                let supportsVision = attrs[MetadataKeys.supportsVision] == MetadataValues.valueTrue
                let supportsAudio  = attrs[MetadataKeys.supportsAudio] == MetadataValues.valueTrue

                var parts: [ContentPart] = []
                if hasImage, let url = ModelPathResolver.fixtureURL("sample_image", withExtension: "jpg") {
                    parts.append(MediaContentParts.fromImageFile(url.path))
                }
                if hasAudio, let url = ModelPathResolver.fixtureURL("sample_audio", withExtension: "wav") {
                    parts.append(MediaContentParts.fromAudioFile(url.path))
                }
                parts.append(ContentPart(type: .text, text: prompt))

                let msgs = [ChatMessage(role: .user, parts: parts, toolResults: [], metadata: [:])]
                let exec = ExecutionSettings(
                    temperature: cfg.temperature, maxTokens: Int32(cfg.maxTokens),
                    topP: 1.0, stopSequences: [], candidateCount: 1,
                    tools: [], toolChoice: nil, constrainedDecoding: nil
                )

                var firstChunkMs = -1.0
                var tokenCount   = 0
                let t0 = CACurrentMediaTime()
                do {
                    try await runStreamingAsync(engine: engine, history: msgs, settings: exec) { _ in
                        let nowMs = (CACurrentMediaTime() - t0) * 1_000
                        if firstChunkMs < 0 { firstChunkMs = nowMs }
                        tokenCount += 1
                    }
                } catch {
                    EngineHolder.shared.unload(key: key)
                    var r = BackendResult(backend: backend, available: true,
                                         error: error.localizedDescription)
                    r.actualBackend = actualBackend; r.backendTier = backendTier
                    r.hadImage = hasImage; r.hadAudio = hasAudio
                    await self.appendBackend(r)
                    continue
                }
                EngineHolder.shared.unload(key: key)

                let totalMs  = (CACurrentMediaTime() - t0) * 1_000
                let decodeMs = totalMs - max(0, firstChunkMs)
                let tps      = decodeMs > 0 ? Double(tokenCount) * 1_000 / decodeMs : 0.0
                var r = BackendResult(
                    backend: backend, available: true,
                    ttftMs: firstChunkMs, totalMs: totalMs,
                    tokenCount: tokenCount, tokensPerSec: tps
                )
                r.actualBackend = actualBackend; r.backendTier = backendTier
                r.contextWindow = contextWindow
                r.supportsVision = supportsVision; r.supportsAudio = supportsAudio
                r.hadImage = hasImage; r.hadAudio = hasAudio
                await self.appendBackend(r)
            }
            await MainActor.run { self.isRunning = false; self.status = "" }
        }
    }

    @MainActor
    private func appendBackend(_ result: BackendResult) {
        results.removeAll { $0.backend == result.backend }
        results.append(result)
    }
}

// MARK: - View

struct BackendScreen: View {
    @StateObject private var vm: BackendViewModel
    @State private var prompt   = "Say hello in one sentence."
    @State private var hasImage = false
    @State private var hasAudio = false

    init(config: ResolvedConfig) {
        _vm = StateObject(wrappedValue: BackendViewModel(config: config))
    }

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 10) {
                deviceInfoSection
                Divider()
                simulatorWarning
                promptField
                attachmentToggles
                statusRow
                resultsSection
                backendButtons
            }
            .padding()
        }
    }

    private var deviceInfoSection: some View {
        VStack(alignment: .leading, spacing: 2) {
            Text("\(vm.deviceInfo["manufacturer"] ?? "") \(vm.deviceInfo["model"] ?? "unknown")")
                .font(.caption).foregroundColor(.secondary)
            Text("Chip: \(vm.deviceInfo["chip_family"] ?? "unknown")  |  Arch: \(vm.deviceInfo["cpu_arch"] ?? "unknown")")
                .font(.caption).foregroundColor(.secondary)
            Text("OS: \(vm.deviceInfo["os_version"] ?? "unknown")")
                .font(.caption).foregroundColor(.secondary)
            Text("Model: \(vm.modelName)")
                .font(.caption).foregroundColor(.secondary)
        }
    }

    @ViewBuilder
    private var simulatorWarning: some View {
        if vm.isSimulator {
            Text("Simulator detected — Image attachment disabled (vision uses GPU, unavailable in simulator).")
                .font(.caption).foregroundColor(.red)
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

    private var attachmentToggles: some View {
        HStack(spacing: 8) {
            Toggle(isOn: $hasImage) {
                Label(hasImage ? "Image" : "Image", systemImage: hasImage ? "camera.fill" : "photo")
                    .font(.caption)
            }
            .toggleStyle(.button)
            .buttonStyle(.bordered)
            .tint(hasImage ? .accentColor : .secondary)
            .disabled(vm.isRunning || vm.isSimulator)

            Toggle(isOn: $hasAudio) {
                Label(hasAudio ? "Audio" : "Audio", systemImage: hasAudio ? "music.note" : "speaker.slash")
                    .font(.caption)
            }
            .toggleStyle(.button)
            .buttonStyle(.bordered)
            .tint(hasAudio ? .accentColor : .secondary)
            .disabled(vm.isRunning)

            if hasImage || hasAudio {
                let attached: [String] = [
                    hasImage ? "sample_image.jpg" : nil,
                    hasAudio ? "sample_audio.wav" : nil
                ].compactMap { $0 }
                Text(attached.joined(separator: ", "))
                    .font(.caption2)
                    .foregroundColor(.accentColor)
            }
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
    }

    private var resultsSection: some View {
        VStack(spacing: 8) {
            if vm.results.isEmpty {
                Text("Tap a button to run inference")
                    .font(.caption).foregroundColor(.secondary)
                    .frame(maxWidth: .infinity, alignment: .center)
                    .padding()
                    .overlay(RoundedRectangle(cornerRadius: 8).stroke(Color.secondary.opacity(0.3)))
            } else {
                ForEach(vm.results) { r in BackendResultRow(result: r) }
            }
        }
    }

    private var backendButtons: some View {
        VStack(spacing: 8) {
            HStack(spacing: 8) {
                ForEach(["cpu", "gpu", "npu", "auto"], id: \.self) { backend in
                    let allowed = !vm.isSimulator || backend == "cpu"
                    Button(backend.uppercased()) {
                        vm.runBackend(backend, prompt: prompt,
                                      hasImage: hasImage, hasAudio: hasAudio)
                    }
                    .buttonStyle(.bordered)
                    .disabled(vm.isRunning || !allowed)
                    .frame(maxWidth: .infinity)
                }
            }
            Button("Compare All Backends") {
                vm.runAll(prompt: prompt, hasImage: hasImage, hasAudio: hasAudio)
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

    private var ok: Bool { result.available && result.error == nil }
    private var borderColor: Color { ok ? Color.accentColor.opacity(0.6) : .red.opacity(0.5) }

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            HStack {
                Text(result.backend.uppercased())
                    .font(.caption.weight(.bold))
                    .foregroundColor(ok ? .primary : .red)
                Spacer()
                if ok, !result.actualBackend.isEmpty {
                    let tierLabel: String = {
                        switch result.backendTier {
                        case MetadataValues.tierCpuFallback: return " ⚠ fallback"
                        case MetadataValues.tierTextOnly: return " ⚠ text-only"
                        default:            return ""
                        }
                    }()
                    Text("→ \(result.actualBackend.uppercased())\(tierLabel)")
                        .font(.caption2)
                        .foregroundColor(result.backendTier == MetadataValues.tierRequested || result.backendTier.isEmpty
                            ? .secondary : .red)
                }
            }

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
                let tags: [String] = {
                    var list: [String] = []
                    if !result.contextWindow.isEmpty && result.contextWindow != "unknown" {
                        list.append("CTX \(result.contextWindow)")
                    }
                    if result.hadImage { list.append("📷 image") }
                    if result.hadAudio { list.append("🎵 audio") }
                    if result.supportsVision && !result.hadImage { list.append("Vision ✓") }
                    if result.supportsAudio  && !result.hadAudio { list.append("Audio ✓") }
                    return list
                }()
                if !tags.isEmpty {
                    Text(tags.joined(separator: "  ·  ")).font(.caption2).foregroundColor(.secondary)
                }
            }
        }
        .padding(10)
        .frame(maxWidth: .infinity, alignment: .leading)
        .overlay(RoundedRectangle(cornerRadius: 8).stroke(borderColor))
    }
}

// MARK: - MetricPill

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
