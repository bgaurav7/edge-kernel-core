package com.cortexswarm.cortexkernel.bench

import android.app.Application
import com.cortexswarm.cortexkernel.bench.harness.AppContextHolder

/**
 * Loads native libraries before JNI. Names match CMake `OUTPUT_NAME` for Android
 * (`CortexKernelMemory`, `CortexKernelCore`, `CortexKernelAiLiteRtLm` from CMake).
 */
class CortexKernelBenchApplication : Application() {
    override fun onCreate() {
        super.onCreate()
        System.loadLibrary("CortexKernelCore")
        System.loadLibrary("CortexKernelMemory")
        System.loadLibrary("CortexKernelAiLiteRtLm")
        AppContextHolder.init(this)
    }
}
