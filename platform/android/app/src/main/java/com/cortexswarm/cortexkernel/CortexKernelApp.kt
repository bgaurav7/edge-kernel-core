package com.cortexswarm.cortexkernel

import android.app.Application

class CortexKernelApp : Application() {
    override fun onCreate() {
        super.onCreate()
        System.loadLibrary("CortexKernel")
    }
}
