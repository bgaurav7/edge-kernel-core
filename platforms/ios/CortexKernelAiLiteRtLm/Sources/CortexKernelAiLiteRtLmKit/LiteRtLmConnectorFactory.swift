@_exported import CortexKernelAiLiteRtLm
@_exported import CortexKernelCore
import Foundation

/// Creates LiteRT-LM connectors. On iOS, native code is linked via the xcframework — no manual load step.
public enum LiteRtLmConnectorFactory {

    /// No-op on iOS (frameworks are linked at build time). Provided for API parity with Android.
    public static func ensureNativeLibrariesLoaded() {}

    /// Returns a new chat connector for `modelPath` (absolute path to a `.litertlm` bundle).
    public static func chatCompletion(
        modelPath: String,
        settings: AiSettings? = nil
    ) -> LiteRtLmChatCompletion {
        let resolvedSettings = settings ?? defaultSettings(modelPath: modelPath)
        return LiteRtLm.makeChatCompletion(modelPath: modelPath, settings: resolvedSettings) as! LiteRtLmChatCompletion
    }

    /// Returns a new embedding connector for `modelPath`.
    public static func embedding(
        modelPath: String,
        settings: AiSettings? = nil
    ) -> LiteRtLmEmbedding {
        let resolvedSettings = settings ?? defaultSettings(modelPath: modelPath)
        return LiteRtLm.makeEmbedding(modelPath: modelPath, settings: resolvedSettings) as! LiteRtLmEmbedding
    }

    private static func defaultSettings(modelPath: String) -> AiSettings {
        var settings = AiSettings(modelPath: modelPath)
        settings.accelerator = .auto
        settings.numThreads = 4
        settings.enableVision = true
        settings.enableAudio = true
        settings.visionAccelerator = .gpu
        settings.audioAccelerator = .cpu
        settings.allowFallback = true
        settings.waitTimeoutSeconds = 120
        settings.maxBatchSize = 1
        settings.normalizeEmbeddings = true
        settings.historyOverflowPolicy = .rollingWindow
        return settings
    }
}
