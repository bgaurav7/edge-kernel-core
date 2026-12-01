package io.github.bgaurav7.litekernel.memory.inmemory.internal

import androidx.annotation.RestrictTo
import io.github.bgaurav7.litekernel.core.internal.NativeLibraryLoader

/**
 * Loads [libLiteKernelMemory.so] after [libLiteKernelCore.so].
 * For LiteKernel library modules only — not part of the public app API.
 */
@RestrictTo(RestrictTo.Scope.LIBRARY_GROUP)
object MemoryNativeLibraryLoader {
    @Volatile
    private var loaded = false

    @Synchronized
    fun ensureLoaded() {
        if (loaded) return
        NativeLibraryLoader.ensureLoaded()
        System.loadLibrary("LiteKernelMemory")
        loaded = true
    }
}
