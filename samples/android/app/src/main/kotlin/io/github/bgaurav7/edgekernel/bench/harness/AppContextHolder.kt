package io.github.bgaurav7.edgekernel.bench.harness

import android.app.Application
import io.github.bgaurav7.edgekernel.ai.litertlm.LiteRtLmConnectorFactory
import io.github.bgaurav7.edgekernel.memory.inmemory.MemoryConnectorFactory

object AppContextHolder {
    lateinit var app: Application
        private set

    fun init(application: Application) {
        app = application
        LiteRtLmConnectorFactory.ensureNativeLibrariesLoaded()
        MemoryConnectorFactory.ensureNativeLibrariesLoaded()
    }
}
