package io.github.bgaurav7.edgekernel.memory.inmemory

import io.github.bgaurav7.edgekernel.core.memory.Memory
import io.github.bgaurav7.edgekernel.memory.inmemory.internal.MemoryNativeLibraryLoader

/**
 * Creates in-memory [Memory] clients with automatic native library loading.
 * Apps do not need to call [System.loadLibrary].
 */
object MemoryConnectorFactory {

    /** Loads JNI libraries for Core and Memory. Safe to call multiple times. */
    fun ensureNativeLibrariesLoaded() {
        MemoryNativeLibraryLoader.ensureLoaded()
    }

    private val lock = Any()
    private val clients = mutableMapOf<String, Memory>()

    /**
     * Returns a shared [Memory] client for [name].
     */
    fun memory(name: String): Memory {
        MemoryNativeLibraryLoader.ensureLoaded()
        synchronized(lock) {
            clients[name]?.let { return it }
            return Memory(name).also { clients[name] = it }
        }
    }
}
