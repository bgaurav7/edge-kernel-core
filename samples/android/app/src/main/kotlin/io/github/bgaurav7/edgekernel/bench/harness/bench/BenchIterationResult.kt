package io.github.bgaurav7.edgekernel.bench.harness.bench

data class BenchIterationResult(
    val iteration: Int,      // 1-based for measured; negative for warmup (-2, -1)
    val isWarmup: Boolean,
    val ttftMs: Long,
    val totalMs: Long,
    val tokenCount: Int,
    val memDeltaMb: Long
)
