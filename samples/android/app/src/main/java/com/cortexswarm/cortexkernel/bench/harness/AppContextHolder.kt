package com.cortexswarm.cortexkernel.bench.harness

import android.app.Application
import com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmConnectorFactory
import com.cortexswarm.cortexkernel.memory.inmemory.MemoryConnectorFactory

object AppContextHolder {
    lateinit var app: Application
        private set

    fun init(application: Application) {
        app = application
        LiteRtLmConnectorFactory.ensureNativeLibrariesLoaded()
        MemoryConnectorFactory.ensureNativeLibrariesLoaded()
    }
}
