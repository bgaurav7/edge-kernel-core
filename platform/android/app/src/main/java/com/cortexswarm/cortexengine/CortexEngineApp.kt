package com.cortexswarm.cortexengine

import android.app.Application

class CortexEngineApp : Application() {
    override fun onCreate() {
        super.onCreate()
        System.loadLibrary("Greeter")
    }
}
