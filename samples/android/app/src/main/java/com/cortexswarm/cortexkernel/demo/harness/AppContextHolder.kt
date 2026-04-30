package com.cortexswarm.cortexkernel.demo.harness

import android.app.Application

object AppContextHolder {
    lateinit var app: Application
        private set

    fun init(application: Application) {
        app = application
    }
}
