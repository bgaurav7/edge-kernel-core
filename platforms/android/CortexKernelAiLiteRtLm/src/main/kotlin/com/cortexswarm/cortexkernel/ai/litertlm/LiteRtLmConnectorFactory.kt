package com.cortexswarm.cortexkernel.ai.litertlm

import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmAccelerator
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmChatCompletion
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmEmbedding
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmHistoryOverflowPolicy
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmSettings
import com.cortexswarm.cortexkernel.ai.litertlm.internal.LiteRtLmNativeLibraryLoader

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
        settings: LiteRtLmSettings = defaultSettings(modelPath),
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
        settings: LiteRtLmSettings = defaultSettings(modelPath),
    ): LiteRtLmEmbedding {
        LiteRtLmNativeLibraryLoader.ensureLoaded()
        embeddingEngine?.let { return it }
        synchronized(this) {
            embeddingEngine?.let { return it }
            return LiteRtLmEmbedding(modelPath, settings).also { embeddingEngine = it }
        }
    }

    private fun defaultSettings(modelPath: String): LiteRtLmSettings {
        val settings = LiteRtLmSettings(modelPath)
        settings.accelerator = LiteRtLmAccelerator.AUTO
        settings.waitTimeoutSeconds = 120
        settings.historyOverflowPolicy = LiteRtLmHistoryOverflowPolicy.ROLLING_WINDOW
        return settings
    }
}
