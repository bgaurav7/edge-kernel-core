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
            // AUTO builds a fallback chain (GPU→CPU) by design.
            // Explicit backends are strict — if GPU/NPU is unavailable, fail so the
            // caller can show "Not available" rather than silently running CPU.
            settings.allowFallback = backend.lowercase() == "auto"
            settings.waitTimeoutSeconds = 120
            settings.historyOverflowPolicy = LiteRtLmHistoryOverflowPolicy.ROLLING_WINDOW
            LiteRtLmChatCompletion(path, settings)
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

    // Single entry-point for backend tests: any backend + optional modalities.
    @Synchronized
    fun loadWithModalities(path: String, backend: String,
                           vision: Boolean, audio: Boolean): LiteRtLmChatCompletion {
        val key = buildString {
            append("$path:$backend")
            if (vision) append(":vision")
            if (audio)  append(":audio")
        }
        return engines.getOrPut(key) {
            val settings = LiteRtLmSettings(path)
            settings.accelerator = when (backend.lowercase()) {
                "gpu"  -> LiteRtLmAccelerator.GPU
                "npu"  -> LiteRtLmAccelerator.NPU
                "auto" -> LiteRtLmAccelerator.AUTO
                else   -> LiteRtLmAccelerator.CPU
            }
            settings.allowFallback         = backend.lowercase() == "auto"
            settings.enableVision          = vision
            settings.enableAudio           = audio
            settings.visionAccelerator     = LiteRtLmAccelerator.GPU
            settings.audioAccelerator      = LiteRtLmAccelerator.CPU
            settings.waitTimeoutSeconds    = 120
            settings.historyOverflowPolicy = LiteRtLmHistoryOverflowPolicy.ROLLING_WINDOW
            LiteRtLmChatCompletion(path, settings)
        }
    }

    fun keyForModalities(path: String, backend: String,
                         vision: Boolean, audio: Boolean): String = buildString {
        append("$path:$backend")
        if (vision) append(":vision")
        if (audio)  append(":audio")
    }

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
