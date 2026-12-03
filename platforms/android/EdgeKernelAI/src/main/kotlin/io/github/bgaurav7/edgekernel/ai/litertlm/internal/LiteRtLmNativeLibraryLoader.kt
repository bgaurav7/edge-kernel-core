package io.github.bgaurav7.edgekernel.ai.litertlm.internal

import androidx.annotation.RestrictTo
import io.github.bgaurav7.edgekernel.core.internal.NativeLibraryLoader

/**
 * Loads [libEdgeKernelAI.so] after [libEdgeKernelCore.so].
 * For EdgeKernel library modules only — not part of the public app API.
 */
@RestrictTo(RestrictTo.Scope.LIBRARY_GROUP)
object LiteRtLmNativeLibraryLoader {
    @Volatile
    private var loaded = false

    @Synchronized
    fun ensureLoaded() {
        if (loaded) return
        NativeLibraryLoader.ensureLoaded()
        System.loadLibrary("EdgeKernelAI")
        loaded = true
    }
}
