@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import Foundation

struct BackendProbeResult: Sendable {
    let backend: String
    let available: Bool
    let error: String?

    init(backend: String, available: Bool, error: String? = nil) {
        self.backend   = backend
        self.available = available
        self.error     = error
    }
}

actor BackendProber {

    static let shared = BackendProber()
    private var cache: [String: BackendProbeResult] = [:]

    private init() {}

    func probe(backend: String) async -> BackendProbeResult {
        if let cached = cache[backend] { return cached }

        let relativePath = "litertlm/gemma-4-E2B-it.litertlm"
        guard ModelPathResolver.exists(relativePath) else {
            let result = BackendProbeResult(
                backend: backend, available: false, error: "Model file not found for probing"
            )
            cache[backend] = result
            return result
        }

        let path = ModelPathResolver.resolve(relativePath)
        let key  = EngineHolder.shared.keyFor(path: path, backend: backend)

        let result: BackendProbeResult
        do {
            let engine = EngineHolder.shared.load(path: path, backend: backend)
            // iOS init is non-throwing — run a 1-token inference to detect actual
            // backend availability. If allowFallback is false and the hardware
            // backend is unavailable, onError fires → runStreamingAsync throws.
            let probe = ChatMessage(
                role: .user,
                parts: [ContentPart(type: .text, text: "Hi", metadata: [:])],
                toolResults: [], metadata: [:]
            )
            let exec = ExecutionSettings(
                temperature: 1.0, maxTokens: 1, topP: 1.0,
                stopSequences: [], candidateCount: 1,
                tools: [], toolChoice: nil, constrainedDecoding: nil
            )
            try await runStreamingAsync(engine: engine, history: [probe], settings: exec) { _ in }
            EngineHolder.shared.unload(key: key)
            result = BackendProbeResult(backend: backend, available: true)
        } catch {
            EngineHolder.shared.unload(key: key)
            result = BackendProbeResult(backend: backend, available: false, error: error.localizedDescription)
        }
        cache[backend] = result
        return result
    }

    func probeAll(backends: [String] = ["cpu", "gpu"]) async -> [BackendProbeResult] {
        var results: [BackendProbeResult] = []
        for backend in backends {
            results.append(await probe(backend: backend))
        }
        return results
    }

    func clearCache() {
        cache.removeAll()
    }
}
