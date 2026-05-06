@preconcurrency import CortexKernelAiLiteRtLm
import Foundation

final class EngineHolder: @unchecked Sendable {

    static let shared = EngineHolder()
    private let lock = NSLock()
    private var engines: [String: LiteRtLmChatCompletion] = [:]

    private init() {}

    func load(path: String, backend: String) -> LiteRtLmChatCompletion {
        let key = keyFor(path: path, backend: backend)
        lock.lock()
        if let existing = engines[key] { lock.unlock(); return existing }
        lock.unlock()

        let accelerator: LiteRtLmAccelerator
        switch backend.lowercased() {
        case "gpu":  accelerator = .gpu
        case "npu":  accelerator = .npu
        case "auto": accelerator = .auto
        default:     accelerator = .cpu
        }

        let settings = LiteRtLmSettings(
            modelPath:             path,
            accelerator:           accelerator,
            numThreads:            4,
            enableVision:          false,
            enableAudio:           false,
            visionAccelerator:     .gpu,
            audioAccelerator:      .cpu,
            allowFallback:         backend.lowercased() == "auto",
            waitTimeoutSeconds:    120,
            maxBatchSize:          1,
            normalizeEmbeddings:   true,
            historyOverflowPolicy: .rollingWindow
        )
        let engine = LiteRtLmChatCompletion(modelId: path, settings: settings)

        lock.lock()
        engines[key] = engine
        lock.unlock()
        return engine
    }

    func unload(key: String) {
        lock.lock(); defer { lock.unlock() }
        engines.removeValue(forKey: key)
    }

    func get(key: String) -> LiteRtLmChatCompletion? {
        lock.lock(); defer { lock.unlock() }
        return engines[key]
    }

    func isLoaded(key: String) -> Bool {
        lock.lock(); defer { lock.unlock() }
        return engines[key] != nil
    }

    func keyFor(path: String, backend: String) -> String { "\(path):\(backend)" }

    func loadForVision(path: String) -> LiteRtLmChatCompletion {
        cacheEngine(key: "\(path):vision") {
            LiteRtLmChatCompletion(modelId: path, settings: LiteRtLmSettings(
                modelPath: path, accelerator: .auto, numThreads: 4,
                enableVision: true, enableAudio: false,
                visionAccelerator: .gpu, audioAccelerator: .cpu,
                allowFallback: true, waitTimeoutSeconds: 120,
                maxBatchSize: 1, normalizeEmbeddings: true,
                historyOverflowPolicy: .rollingWindow))
        }
    }

    func loadForAudio(path: String) -> LiteRtLmChatCompletion {
        cacheEngine(key: "\(path):audio") {
            LiteRtLmChatCompletion(modelId: path, settings: LiteRtLmSettings(
                modelPath: path, accelerator: .auto, numThreads: 4,
                enableVision: false, enableAudio: true,
                visionAccelerator: .gpu, audioAccelerator: .cpu,
                allowFallback: true, waitTimeoutSeconds: 120,
                maxBatchSize: 1, normalizeEmbeddings: true,
                historyOverflowPolicy: .rollingWindow))
        }
    }

    func loadForVisionAndAudio(path: String) -> LiteRtLmChatCompletion {
        cacheEngine(key: "\(path):vision+audio") {
            LiteRtLmChatCompletion(modelId: path, settings: LiteRtLmSettings(
                modelPath: path, accelerator: .auto, numThreads: 4,
                enableVision: true, enableAudio: true,
                visionAccelerator: .gpu, audioAccelerator: .cpu,
                allowFallback: true, waitTimeoutSeconds: 120,
                maxBatchSize: 1, normalizeEmbeddings: true,
                historyOverflowPolicy: .rollingWindow))
        }
    }

    private func cacheEngine(key: String, build: () -> LiteRtLmChatCompletion) -> LiteRtLmChatCompletion {
        lock.lock()
        if let existing = engines[key] { lock.unlock(); return existing }
        lock.unlock()
        let engine = build()
        lock.lock(); engines[key] = engine; lock.unlock()
        return engine
    }

    func supportsVision() -> Bool { true }
    func supportsAudio() -> Bool { true }
}
