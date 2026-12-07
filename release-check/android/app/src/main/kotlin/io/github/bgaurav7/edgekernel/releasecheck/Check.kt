package io.github.bgaurav7.edgekernel.releasecheck

import io.github.bgaurav7.edgekernel.ai.litertlm.LiteRtLmConnectorFactory
import io.github.bgaurav7.edgekernel.core.memory.Memory
import io.github.bgaurav7.edgekernel.memory.inmemory.MemoryConnectorFactory

/**
 * Touches one public class from each EdgeKernel library so that compiling
 * this fixture proves the published AARs contain their public API.
 */
object Check {
    fun classNames(): List<String> = listOf(
        Memory::class.java.name,
        MemoryConnectorFactory::class.java.name,
        LiteRtLmConnectorFactory::class.java.name,
    )
}
