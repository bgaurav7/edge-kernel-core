package com.cortexswarm.cortexkernel.core.internal

import androidx.annotation.RestrictTo

/**
 * Loads [libCortexKernelCore.so]. For CortexKernel library modules only — not part of the public app API.
 */
@RestrictTo(RestrictTo.Scope.LIBRARY_GROUP)
object NativeLibraryLoader {
    @Volatile
    private var loaded = false

    @Synchronized
    fun ensureLoaded() {
        if (loaded) return
        System.loadLibrary("CortexKernelCore")
        loaded = true
    }
}
