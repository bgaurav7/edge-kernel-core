package com.cortexswarm.cortexkernel.bench.harness

import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmAccelerator
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmChatCompletion
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmHistoryOverflowPolicy
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmSettings

object EngineHolder {

    private val engines = mutableMapOf<String, LiteRtLmChatCompletion>()

    @Synchronized
    fun load(path: String, backend: String): LiteRtLmChatCompletion {
        val key = keyFor(path, backend)
        return engines.getOrPut(key) {
            val settings = LiteRtLmSettings(path)
            settings.accelerator = when (backend.lowercase()) {
                "gpu"  -> LiteRtLmAccelerator.GPU
                "npu"  -> LiteRtLmAccelerator.NPU
                "auto" -> LiteRtLmAccelerator.AUTO
                else   -> LiteRtLmAccelerator.CPU
            }
            settings.waitTimeoutSeconds = 120
            settings.historyOverflowPolicy = LiteRtLmHistoryOverflowPolicy.ROLLING_WINDOW
            try {
                LiteRtLmChatCompletion(path, settings)
            } catch (ex: Throwable) {
                val isCpu = settings.accelerator == LiteRtLmAccelerator.CPU
                if (!isCpu) {
                    android.util.Log.w(
                        "CortexKernel",
                        "Backend ${settings.accelerator} init failed: ${ex.message}. " +
                        "Retrying with CPU."
                    )
                    val fallbackSettings = LiteRtLmSettings(path)
                    fallbackSettings.accelerator = LiteRtLmAccelerator.CPU
                    fallbackSettings.waitTimeoutSeconds = 120
                    fallbackSettings.historyOverflowPolicy = LiteRtLmHistoryOverflowPolicy.ROLLING_WINDOW
                    LiteRtLmChatCompletion(path, fallbackSettings)
                } else {
                    throw ex
                }
            }
        }
    }

    @Synchronized
    fun unload(key: String) {
        engines.remove(key)
    }

    @Synchronized
    fun get(key: String): LiteRtLmChatCompletion? = engines[key]

    @Synchronized
    fun isLoaded(key: String): Boolean = key in engines

    fun keyFor(path: String, backend: String): String = "$path:$backend"

    @Synchronized
    fun loadForVision(path: String): LiteRtLmChatCompletion {
        val key = "$path:vision"
        return engines.getOrPut(key) {
            val settings = LiteRtLmSettings(path)
            settings.accelerator           = LiteRtLmAccelerator.AUTO
            settings.enableVision          = true
            settings.visionAccelerator     = LiteRtLmAccelerator.GPU
            settings.allowFallback         = true
            settings.waitTimeoutSeconds    = 120
            settings.historyOverflowPolicy = LiteRtLmHistoryOverflowPolicy.ROLLING_WINDOW
            LiteRtLmChatCompletion(path, settings)
        }
    }

    @Synchronized
    fun loadForAudio(path: String): LiteRtLmChatCompletion {
        val key = "$path:audio"
        return engines.getOrPut(key) {
            val settings = LiteRtLmSettings(path)
            settings.accelerator           = LiteRtLmAccelerator.AUTO
            settings.enableAudio           = true
            settings.enableVision          = false
            settings.audioAccelerator      = LiteRtLmAccelerator.CPU
            settings.allowFallback         = true
            settings.waitTimeoutSeconds    = 120
            settings.historyOverflowPolicy = LiteRtLmHistoryOverflowPolicy.ROLLING_WINDOW
            LiteRtLmChatCompletion(path, settings)
        }
    }

    @Synchronized
    fun loadForVisionAndAudio(path: String): LiteRtLmChatCompletion {
        val key = "$path:vision+audio"
        return engines.getOrPut(key) {
            val settings = LiteRtLmSettings(path)
            settings.accelerator           = LiteRtLmAccelerator.AUTO
            settings.enableVision          = true
            settings.enableAudio           = true
            settings.visionAccelerator     = LiteRtLmAccelerator.GPU
            settings.audioAccelerator      = LiteRtLmAccelerator.CPU
            settings.allowFallback         = true
            settings.waitTimeoutSeconds    = 120
            settings.historyOverflowPolicy = LiteRtLmHistoryOverflowPolicy.ROLLING_WINDOW
            LiteRtLmChatCompletion(path, settings)
        }
    }

    fun supportsVision(): Boolean = true
    fun supportsAudio(): Boolean = true
}
