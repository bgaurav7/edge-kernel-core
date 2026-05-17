package com.cortexswarm.cortexkernel.memory.inmemory.internal

import androidx.annotation.RestrictTo
import com.cortexswarm.cortexkernel.core.internal.NativeLibraryLoader

/**
 * Loads [libCortexKernelMemory.so] after [libCortexKernelCore.so].
 * For CortexKernel library modules only — not part of the public app API.
 */
@RestrictTo(RestrictTo.Scope.LIBRARY_GROUP)
object MemoryNativeLibraryLoader {
    @Volatile
    private var loaded = false

    @Synchronized
    fun ensureLoaded() {
        if (loaded) return
        NativeLibraryLoader.ensureLoaded()
        System.loadLibrary("CortexKernelMemory")
        loaded = true
    }
}
