package io.github.bgaurav7.litekernel.ai.litertlm.internal

import androidx.annotation.RestrictTo
import io.github.bgaurav7.litekernel.core.internal.NativeLibraryLoader

/**
 * Loads [libLiteKernelAI.so] after [libLiteKernelCore.so].
 * For LiteKernel library modules only — not part of the public app API.
 */
@RestrictTo(RestrictTo.Scope.LIBRARY_GROUP)
object LiteRtLmNativeLibraryLoader {
    @Volatile
    private var loaded = false

    @Synchronized
    fun ensureLoaded() {
        if (loaded) return
        NativeLibraryLoader.ensureLoaded()
        System.loadLibrary("LiteKernelAI")
        loaded = true
    }
}
