package com.cortexswarm.cortexkernel.demo

import android.app.Application

/** Loads `libcortexkernel.so` before any JNI call; name must match root CMake `OUTPUT_NAME` for Android (`CortexKernel`). */
class CortexKernelDemoApplication : Application() {
    override fun onCreate() {
        super.onCreate()
        System.loadLibrary("CortexKernel")
    }
}
