package com.cortexswarm.cortexkernel.ai.litertlm.internal

import androidx.annotation.RestrictTo
import com.cortexswarm.cortexkernel.core.internal.NativeLibraryLoader

/**
 * Loads [libCortexKernelAiLiteRtLm.so] after [libCortexKernelCore.so].
 * For CortexKernel library modules only — not part of the public app API.
 */
@RestrictTo(RestrictTo.Scope.LIBRARY_GROUP)
object LiteRtLmNativeLibraryLoader {
    @Volatile
    private var loaded = false

    @Synchronized
    fun ensureLoaded() {
        if (loaded) return
        NativeLibraryLoader.ensureLoaded()
        System.loadLibrary("CortexKernelAiLiteRtLm")
        loaded = true
    }
}
