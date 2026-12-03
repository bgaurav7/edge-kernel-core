package io.github.bgaurav7.edgekernel.bench.harness.bench

class BenchAccumulator(private val iterations: Int, val warmup: Int) {

    val ttftNs       = LongArray(iterations)
    val totalNs      = LongArray(iterations)
    val tokenCounts  = IntArray(iterations)
    val memDeltasMb  = LongArray(iterations)

    var writeIndex = 0
        private set

    fun record(ttftNs: Long, totalNs: Long, tokenCount: Int, memDeltaMb: Long) {
        if (writeIndex >= iterations) return
        this.ttftNs[writeIndex]      = ttftNs
        this.totalNs[writeIndex]     = totalNs
        this.tokenCounts[writeIndex] = tokenCount
        this.memDeltasMb[writeIndex] = memDeltaMb
        writeIndex++
    }

    data class Stats(val min: Long, val median: Long, val p95: Long, val max: Long, val mean: Long) {
        fun toMs(): StatsMs = StatsMs(
            min    = min    / 1_000_000L,
            median = median / 1_000_000L,
            p95    = p95    / 1_000_000L,
            max    = max    / 1_000_000L,
            mean   = mean   / 1_000_000L
        )
    }

    data class StatsMs(val min: Long, val median: Long, val p95: Long, val max: Long, val mean: Long)

    fun ttftStats(): Stats  = stats(ttftNs)
    fun totalStats(): Stats = stats(totalNs)

    fun tokensPerSecMedian(): Double {
        if (writeIndex == 0) return 0.0
        val tpsValues = DoubleArray(writeIndex) { i ->
            val decNs = totalNs[i] - ttftNs[i]
            if (decNs > 0) tokenCounts[i] * 1e9 / decNs else 0.0
        }
        tpsValues.sort()
        return tpsValues[tpsValues.size / 2]
    }

    fun memDeltaMax(): Long {
        if (writeIndex == 0) return 0L
        return memDeltasMb.copyOfRange(0, writeIndex).maxOrNull() ?: 0L
    }

    fun memIsStable(): Boolean {
        if (writeIndex < 6) return true
        val firstAvg = (memDeltasMb[0] + memDeltasMb[1] + memDeltasMb[2]) / 3.0
        val lastAvg  = (memDeltasMb[writeIndex - 3] + memDeltasMb[writeIndex - 2] + memDeltasMb[writeIndex - 1]) / 3.0
        return lastAvg <= firstAvg * 1.2
    }

    private fun stats(arr: LongArray): Stats {
        if (writeIndex == 0) return Stats(0L, 0L, 0L, 0L, 0L)
        val sorted = arr.copyOfRange(0, writeIndex).also { it.sort() }
        val min    = sorted.first()
        val max    = sorted.last()
        val median = sorted[sorted.size / 2]
        val p95    = sorted[maxOf(0, minOf(sorted.size - 1, (sorted.size * 0.95).toInt()))]
        val mean   = sorted.average().toLong()
        return Stats(min, median, p95, max, mean)
    }
}
