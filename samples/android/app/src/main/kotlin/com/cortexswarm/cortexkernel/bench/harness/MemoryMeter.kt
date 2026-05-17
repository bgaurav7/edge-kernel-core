package com.cortexswarm.cortexkernel.bench.harness

object MemoryMeter {
    fun currentMb(): Long =
        Runtime.getRuntime().let { it.totalMemory() - it.freeMemory() } / 1_048_576L
}
