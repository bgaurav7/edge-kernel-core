package com.cortexswarm.cortexkernel.bench.harness

import android.app.Application

object AppContextHolder {
    lateinit var app: Application
        private set

    fun init(application: Application) {
        app = application
    }
}
