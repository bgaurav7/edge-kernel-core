package com.cortexswarm.cortexkernel.ai.litertlm

import com.cortexswarm.cortexkernel.core.ai.AiAccelerator
import com.cortexswarm.cortexkernel.core.ai.AiHistoryOverflowPolicy
import com.cortexswarm.cortexkernel.core.ai.AiSettings
import com.cortexswarm.cortexkernel.core.ai.litertlm.LiteRtLm
import com.cortexswarm.cortexkernel.core.ai.litertlm.LiteRtLmChatCompletion
import com.cortexswarm.cortexkernel.core.ai.litertlm.LiteRtLmEmbedding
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

    /**
     * Returns a new [LiteRtLmChatCompletion] for [modelPath] (absolute path to a `.litertlm` bundle).
     */
    fun chatCompletion(
        modelPath: String,
        settings: AiSettings = defaultSettings(modelPath),
    ): LiteRtLmChatCompletion {
        LiteRtLmNativeLibraryLoader.ensureLoaded()
        return LiteRtLm.makeChatCompletion(modelPath, settings) as LiteRtLmChatCompletion
    }

    /**
     * Returns a new [LiteRtLmEmbedding] for [modelPath].
     */
    fun embedding(
        modelPath: String,
        settings: AiSettings = defaultSettings(modelPath),
    ): LiteRtLmEmbedding {
        LiteRtLmNativeLibraryLoader.ensureLoaded()
        return LiteRtLm.makeEmbedding(modelPath, settings) as LiteRtLmEmbedding
    }

    private fun defaultSettings(modelPath: String): AiSettings {
        val settings = AiSettings(modelPath)
        settings.accelerator = AiAccelerator.AUTO
        settings.waitTimeoutSeconds = 120
        settings.historyOverflowPolicy = AiHistoryOverflowPolicy.ROLLING_WINDOW
        return settings
    }
}
