package com.cortexswarm.cortexkernel.demo

import android.app.Application

/**
 * Loads native libraries before JNI. Names match CMake `OUTPUT_NAME` for Android
 * (`CortexKernelMemory`, `CortexKernelCore`, `CortexKernelAiLiteRt` from CMake).
 */
class CortexKernelDemoApplication : Application() {
    override fun onCreate() {
        super.onCreate()
        System.loadLibrary("CortexKernelCore")
        System.loadLibrary("CortexKernelMemory")
        System.loadLibrary("CortexKernelAiLiteRt")
    }
}
