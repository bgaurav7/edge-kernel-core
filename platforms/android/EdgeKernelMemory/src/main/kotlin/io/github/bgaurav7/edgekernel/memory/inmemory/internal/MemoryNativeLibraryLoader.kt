package io.github.bgaurav7.edgekernel.memory.inmemory.internal

import androidx.annotation.RestrictTo
import io.github.bgaurav7.edgekernel.core.internal.NativeLibraryLoader

/**
 * Loads [libEdgeKernelMemory.so] after [libEdgeKernelCore.so].
 * For EdgeKernel library modules only — not part of the public app API.
 */
@RestrictTo(RestrictTo.Scope.LIBRARY_GROUP)
object MemoryNativeLibraryLoader {
    @Volatile
    private var loaded = false

    @Synchronized
    fun ensureLoaded() {
        if (loaded) return
        NativeLibraryLoader.ensureLoaded()
        System.loadLibrary("EdgeKernelMemory")
        loaded = true
    }
}
