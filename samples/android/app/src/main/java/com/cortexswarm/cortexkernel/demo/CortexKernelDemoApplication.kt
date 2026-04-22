package com.cortexswarm.cortexkernel.demo

import android.app.Application

/**
 * Loads native libraries before JNI. Names match CMake `OUTPUT_NAME` for Android
 * (`src/greeter`, `src/kernel`, `src/connectors/litert`).
 */
class CortexKernelDemoApplication : Application() {
    override fun onCreate() {
        super.onCreate()
        System.loadLibrary("CortexKernelGreeter")
        System.loadLibrary("CortexKernel")
        System.loadLibrary("CortexKernelConnectorsLiteRT")
    }
}
