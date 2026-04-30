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
            _ = EngineHolder.shared.load(path: path, backend: backend)
            EngineHolder.shared.unload(key: key)
            result = BackendProbeResult(backend: backend, available: true)
        } catch {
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
