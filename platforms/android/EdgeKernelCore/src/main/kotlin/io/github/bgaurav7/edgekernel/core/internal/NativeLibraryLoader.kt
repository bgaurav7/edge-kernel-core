package io.github.bgaurav7.edgekernel.core.internal

import androidx.annotation.RestrictTo

/**
 * Loads [libEdgeKernelCore.so]. For EdgeKernel library modules only — not part of the public app API.
 */
@RestrictTo(RestrictTo.Scope.LIBRARY_GROUP)
object NativeLibraryLoader {
    @Volatile
    private var loaded = false

    @Synchronized
    fun ensureLoaded() {
        if (loaded) return
        System.loadLibrary("EdgeKernelCore")
        loaded = true
    }
}
