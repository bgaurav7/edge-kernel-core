package io.github.bgaurav7.litekernel.core.internal

import androidx.annotation.RestrictTo

/**
 * Loads [libLiteKernelCore.so]. For LiteKernel library modules only — not part of the public app API.
 */
@RestrictTo(RestrictTo.Scope.LIBRARY_GROUP)
object NativeLibraryLoader {
    @Volatile
    private var loaded = false

    @Synchronized
    fun ensureLoaded() {
        if (loaded) return
        System.loadLibrary("LiteKernelCore")
        loaded = true
    }
}
