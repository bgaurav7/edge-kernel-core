package io.github.bgaurav7.edgekernel.bench.harness

import io.github.bgaurav7.edgekernel.core.ai.AiAccelerator
import io.github.bgaurav7.edgekernel.core.ai.litertlm.LiteRtLm
import io.github.bgaurav7.edgekernel.core.ai.litertlm.LiteRtLmChatCompletion
import io.github.bgaurav7.edgekernel.core.ai.AiHistoryOverflowPolicy
import io.github.bgaurav7.edgekernel.core.ai.AiSettings

object EngineHolder {

    private val engines = mutableMapOf<String, LiteRtLmChatCompletion>()

    @Synchronized
    fun load(path: String, backend: String): LiteRtLmChatCompletion {
        val key = keyFor(path, backend)
        return engines.getOrPut(key) {
            val settings = AiSettings(path)
            settings.accelerator = when (backend.lowercase()) {
                "gpu"  -> AiAccelerator.GPU
                "npu"  -> AiAccelerator.NPU
                "auto" -> AiAccelerator.AUTO
                else   -> AiAccelerator.CPU
            }
            // AUTO builds a fallback chain (GPU→CPU) by design.
            // Explicit backends are strict — if GPU/NPU is unavailable, fail so the
            // caller can show "Not available" rather than silently running CPU.
            settings.allowFallback = backend.lowercase() == "auto"
            settings.waitTimeoutSeconds = 120
            settings.historyOverflowPolicy = AiHistoryOverflowPolicy.ROLLING_WINDOW
            LiteRtLm.makeChatCompletion(path, settings) as LiteRtLmChatCompletion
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
            val settings = AiSettings(path)
            settings.accelerator = when (backend.lowercase()) {
                "gpu"  -> AiAccelerator.GPU
                "npu"  -> AiAccelerator.NPU
                "auto" -> AiAccelerator.AUTO
                else   -> AiAccelerator.CPU
            }
            settings.allowFallback         = backend.lowercase() == "auto"
            settings.enableVision          = vision
            settings.enableAudio           = audio
            settings.visionAccelerator     = AiAccelerator.GPU
            settings.audioAccelerator      = AiAccelerator.CPU
            settings.waitTimeoutSeconds    = 120
            settings.historyOverflowPolicy = AiHistoryOverflowPolicy.ROLLING_WINDOW
            LiteRtLm.makeChatCompletion(path, settings) as LiteRtLmChatCompletion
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
            val settings = AiSettings(path)
            settings.accelerator           = AiAccelerator.AUTO
            settings.enableVision          = true
            settings.visionAccelerator     = AiAccelerator.GPU
            settings.allowFallback         = true
            settings.waitTimeoutSeconds    = 120
            settings.historyOverflowPolicy = AiHistoryOverflowPolicy.ROLLING_WINDOW
            LiteRtLm.makeChatCompletion(path, settings) as LiteRtLmChatCompletion
        }
    }

    @Synchronized
    fun loadForAudio(path: String): LiteRtLmChatCompletion {
        val key = "$path:audio"
        return engines.getOrPut(key) {
            val settings = AiSettings(path)
            settings.accelerator           = AiAccelerator.AUTO
            settings.enableAudio           = true
            settings.enableVision          = false
            settings.audioAccelerator      = AiAccelerator.CPU
            settings.allowFallback         = true
            settings.waitTimeoutSeconds    = 120
            settings.historyOverflowPolicy = AiHistoryOverflowPolicy.ROLLING_WINDOW
            LiteRtLm.makeChatCompletion(path, settings) as LiteRtLmChatCompletion
        }
    }

    @Synchronized
    fun loadForVisionAndAudio(path: String): LiteRtLmChatCompletion {
        val key = "$path:vision+audio"
        return engines.getOrPut(key) {
            val settings = AiSettings(path)
            settings.accelerator           = AiAccelerator.AUTO
            settings.enableVision          = true
            settings.enableAudio           = true
            settings.visionAccelerator     = AiAccelerator.GPU
            settings.audioAccelerator      = AiAccelerator.CPU
            settings.allowFallback         = true
            settings.waitTimeoutSeconds    = 120
            settings.historyOverflowPolicy = AiHistoryOverflowPolicy.ROLLING_WINDOW
            LiteRtLm.makeChatCompletion(path, settings) as LiteRtLmChatCompletion
        }
    }
}
