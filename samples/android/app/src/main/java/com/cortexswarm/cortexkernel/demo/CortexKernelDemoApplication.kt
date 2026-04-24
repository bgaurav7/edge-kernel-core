package com.cortexswarm.cortexkernel.demo

import android.app.Application

/**
 * Loads native libraries before JNI. Names match CMake `OUTPUT_NAME` for Android
 * (`connectors/memory/inmemory`, `core/kernel`, `connectors/ai/litert`).
 */
class CortexKernelDemoApplication : Application() {
    override fun onCreate() {
        super.onCreate()
        System.loadLibrary("CortexKernelCore")
        System.loadLibrary("CortexKernelMemory")
        System.loadLibrary("CortexKernelAILiteRT")
    }
}
