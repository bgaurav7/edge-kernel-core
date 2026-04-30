package com.cortexswarm.cortexkernel.demo.harness

import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmAccelerator
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmChatCompletion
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
}
