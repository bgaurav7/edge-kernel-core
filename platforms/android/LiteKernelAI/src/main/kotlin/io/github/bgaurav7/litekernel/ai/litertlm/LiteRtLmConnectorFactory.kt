package io.github.bgaurav7.litekernel.ai.litertlm

import io.github.bgaurav7.litekernel.core.ai.AiAccelerator
import io.github.bgaurav7.litekernel.core.ai.AiHistoryOverflowPolicy
import io.github.bgaurav7.litekernel.core.ai.AiSettings
import io.github.bgaurav7.litekernel.core.ai.litertlm.LiteRtLmChatCompletion
import io.github.bgaurav7.litekernel.core.ai.litertlm.LiteRtLmEmbedding
import io.github.bgaurav7.litekernel.ai.litertlm.internal.LiteRtLmNativeLibraryLoader

/**
 * Creates LiteRT-LM connectors with automatic native library loading.
 * Apps do not need to call [System.loadLibrary].
 */
object LiteRtLmConnectorFactory {

    /** Loads JNI libraries for Core and LiteRT-LM. Safe to call multiple times. */
    fun ensureNativeLibrariesLoaded() {
        LiteRtLmNativeLibraryLoader.ensureLoaded()
    }

    @Volatile
    private var chatEngine: LiteRtLmChatCompletion? = null

    @Volatile
    private var embeddingEngine: LiteRtLmEmbedding? = null

    /**
     * Returns a shared [LiteRtLmChatCompletion] for [modelPath] (absolute path to a `.litertlm` bundle).
     */
    fun chatCompletion(
        modelPath: String,
        settings: AiSettings = defaultSettings(modelPath),
    ): LiteRtLmChatCompletion {
        LiteRtLmNativeLibraryLoader.ensureLoaded()
        chatEngine?.let { return it }
        synchronized(this) {
            chatEngine?.let { return it }
            return LiteRtLmChatCompletion(modelPath, settings).also { chatEngine = it }
        }
    }

    /**
     * Returns a shared [LiteRtLmEmbedding] for [modelPath].
     */
    fun embedding(
        modelPath: String,
        settings: AiSettings = defaultSettings(modelPath),
    ): LiteRtLmEmbedding {
        LiteRtLmNativeLibraryLoader.ensureLoaded()
        embeddingEngine?.let { return it }
        synchronized(this) {
            embeddingEngine?.let { return it }
            return LiteRtLmEmbedding(modelPath, settings).also { embeddingEngine = it }
        }
    }

    private fun defaultSettings(modelPath: String): AiSettings {
        val settings = AiSettings(modelPath)
        settings.accelerator = AiAccelerator.AUTO
        settings.waitTimeoutSeconds = 120
        settings.historyOverflowPolicy = AiHistoryOverflowPolicy.ROLLING_WINDOW
        return settings
    }
}
