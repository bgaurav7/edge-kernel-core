package io.github.bgaurav7.litekernel.bench.harness

object MemoryMeter {
    fun currentMb(): Long =
        Runtime.getRuntime().let { it.totalMemory() - it.freeMemory() } / 1_048_576L
}
