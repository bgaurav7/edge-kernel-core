@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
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

        let accelerator: AiAccelerator
        switch backend.lowercased() {
        case "gpu":  accelerator = .gpu
        case "npu":  accelerator = .npu
        case "auto": accelerator = .auto
        default:     accelerator = .cpu
        }

        let settings = AiSettings(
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
        let engine = LiteRtLm.makeChatCompletion(modelPath: path, settings: settings) as! LiteRtLmChatCompletion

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

    // Single entry-point for backend tests: supports any combination of
    // text backend + optional vision/audio modalities in one engine.
    func loadWithModalities(path: String, backend: String,
                            vision: Bool, audio: Bool) -> LiteRtLmChatCompletion {
        var key = "\(path):\(backend)"
        if vision { key += ":vision" }
        if audio  { key += ":audio" }
        return cacheEngine(key: key) {
            let accel: AiAccelerator
            switch backend.lowercased() {
            case "gpu":  accel = .gpu
            case "npu":  accel = .npu
            case "auto": accel = .auto
            default:     accel = .cpu
            }
            return LiteRtLm.makeChatCompletion(modelPath: path, settings: AiSettings(
                modelPath: path, accelerator: accel, numThreads: 4,
                enableVision: vision, enableAudio: audio,
                visionAccelerator: .gpu, audioAccelerator: .cpu,
                allowFallback: backend.lowercased() == "auto",
                waitTimeoutSeconds: 120, maxBatchSize: 1,
                normalizeEmbeddings: true,
                historyOverflowPolicy: .rollingWindow)) as! LiteRtLmChatCompletion
        }
    }

    func keyForModalities(path: String, backend: String, vision: Bool, audio: Bool) -> String {
        var key = "\(path):\(backend)"
        if vision { key += ":vision" }
        if audio  { key += ":audio" }
        return key
    }

    func loadForVision(path: String) -> LiteRtLmChatCompletion {
        cacheEngine(key: "\(path):vision") {
            LiteRtLm.makeChatCompletion(modelPath: path, settings: AiSettings(
                modelPath: path, accelerator: .auto, numThreads: 4,
                enableVision: true, enableAudio: false,
                visionAccelerator: .gpu, audioAccelerator: .cpu,
                allowFallback: true, waitTimeoutSeconds: 120,
                maxBatchSize: 1, normalizeEmbeddings: true,
                historyOverflowPolicy: .rollingWindow)) as! LiteRtLmChatCompletion
        }
    }

    func loadForAudio(path: String) -> LiteRtLmChatCompletion {
        cacheEngine(key: "\(path):audio") {
            LiteRtLm.makeChatCompletion(modelPath: path, settings: AiSettings(
                modelPath: path, accelerator: .auto, numThreads: 4,
                enableVision: false, enableAudio: true,
                visionAccelerator: .gpu, audioAccelerator: .cpu,
                allowFallback: true, waitTimeoutSeconds: 120,
                maxBatchSize: 1, normalizeEmbeddings: true,
                historyOverflowPolicy: .rollingWindow)) as! LiteRtLmChatCompletion
        }
    }

    func loadForVisionAndAudio(path: String) -> LiteRtLmChatCompletion {
        cacheEngine(key: "\(path):vision+audio") {
            LiteRtLm.makeChatCompletion(modelPath: path, settings: AiSettings(
                modelPath: path, accelerator: .auto, numThreads: 4,
                enableVision: true, enableAudio: true,
                visionAccelerator: .gpu, audioAccelerator: .cpu,
                allowFallback: true, waitTimeoutSeconds: 120,
                maxBatchSize: 1, normalizeEmbeddings: true,
                historyOverflowPolicy: .rollingWindow)) as! LiteRtLmChatCompletion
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
}
