package com.cortexswarm.cortexkernel.demo

import android.app.Application
import com.cortexswarm.cortexkernel.demo.harness.AppContextHolder

/**
 * Loads native libraries before JNI. Names match CMake `OUTPUT_NAME` for Android
 * (`CortexKernelMemory`, `CortexKernelCore`, `CortexKernelAiLiteRtLm` from CMake).
 */
class CortexKernelDemoApplication : Application() {
    override fun onCreate() {
        super.onCreate()
        System.loadLibrary("CortexKernelCore")
        System.loadLibrary("CortexKernelMemory")
        System.loadLibrary("CortexKernelAiLiteRtLm")
        AppContextHolder.init(this)
    }
}
