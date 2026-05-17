@_exported import CortexKernelAiLiteRtLm
import Foundation

/// Creates LiteRT-LM connectors. On iOS, native code is linked via the xcframework — no manual load step.
public enum LiteRtLmConnectorFactory {
    private nonisolated(unsafe) static var chatEngine: LiteRtLmChatCompletion?
    private nonisolated(unsafe) static var embeddingEngine: LiteRtLmEmbedding?
    private static let lock = NSLock()

    /// No-op on iOS (frameworks are linked at build time). Provided for API parity with Android.
    public static func ensureNativeLibrariesLoaded() {}

    /// Returns a shared chat connector for `modelPath` (absolute path to a `.litertlm` bundle).
    public static func chatCompletion(
        modelPath: String,
        settings: LiteRtLmSettings? = nil
    ) -> LiteRtLmChatCompletion {
        lock.lock()
        defer { lock.unlock() }
        if let chatEngine { return chatEngine }
        let resolvedSettings = settings ?? defaultSettings(modelPath: modelPath)
        let engine = LiteRtLmChatCompletion(modelId: modelPath, settings: resolvedSettings)
        chatEngine = engine
        return engine
    }

    /// Returns a shared embedding connector for `modelPath`.
    public static func embedding(
        modelPath: String,
        settings: LiteRtLmSettings? = nil
    ) -> LiteRtLmEmbedding {
        lock.lock()
        defer { lock.unlock() }
        if let embeddingEngine { return embeddingEngine }
        let resolvedSettings = settings ?? defaultSettings(modelPath: modelPath)
        let engine = LiteRtLmEmbedding(modelId: modelPath, settings: resolvedSettings)
        embeddingEngine = engine
        return engine
    }

    private static func defaultSettings(modelPath: String) -> LiteRtLmSettings {
        LiteRtLmSettings(
            modelPath: modelPath,
            accelerator: .auto,
            numThreads: 4,
            enableVision: true,
            enableAudio: true,
            visionAccelerator: .gpu,
            audioAccelerator: .cpu,
            allowFallback: true,
            waitTimeoutSeconds: 120,
            maxBatchSize: 1,
            normalizeEmbeddings: true,
            historyOverflowPolicy: .rollingWindow
        )
    }
}
