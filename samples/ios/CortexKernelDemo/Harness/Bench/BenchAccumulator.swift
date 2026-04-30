import Foundation

final class BenchAccumulator: @unchecked Sendable {

    let iterations: Int
    let warmup: Int

    private(set) var ttftMs:      [Double]
    private(set) var totalMs:     [Double]
    private(set) var tokenCounts: [Int]
    private(set) var memDeltasMb: [Double]
    private(set) var writeIndex  = 0

    struct Stats {
        let min: Double
        let median: Double
        let p95: Double
        let max: Double
        let mean: Double
    }

    init(iterations: Int, warmup: Int) {
        self.iterations = iterations
        self.warmup     = warmup
        ttftMs          = [Double](repeating: 0, count: iterations)
        totalMs         = [Double](repeating: 0, count: iterations)
        tokenCounts     = [Int](repeating: 0, count: iterations)
        memDeltasMb     = [Double](repeating: 0, count: iterations)
    }

    func record(ttft: Double, total: Double, tokens: Int, memDelta: Double) {
        guard writeIndex < iterations else { return }
        ttftMs[writeIndex]      = ttft
        totalMs[writeIndex]     = total
        tokenCounts[writeIndex] = tokens
        memDeltasMb[writeIndex] = memDelta
        writeIndex += 1
    }

    func ttftStats() -> Stats  { makeStats(ttftMs) }
    func totalStats() -> Stats { makeStats(totalMs) }

    func tokensPerSecMedian() -> Double {
        let tps: [Double] = zip(totalMs, zip(ttftMs, tokenCounts)).map { total, pair in
            let (ttft, tokens) = pair
            let decode = total - max(0, ttft)
            return decode > 0 ? Double(tokens) * 1_000 / decode : 0
        }
        return medianOf(tps)
    }

    func memDeltaMax() -> Double { memDeltasMb.max() ?? 0 }
    func memIsStable() -> Bool   { memDeltaMax() < 50 }

    private func makeStats(_ arr: [Double]) -> Stats {
        let sorted = arr.sorted()
        let n      = sorted.count
        guard n > 0 else { return Stats(min: 0, median: 0, p95: 0, max: 0, mean: 0) }
        let mid    = n / 2
        let med    = n % 2 == 0 ? (sorted[mid - 1] + sorted[mid]) / 2 : sorted[mid]
        let p95idx = min(Int(Double(n) * 0.95), n - 1)
        let mean   = arr.reduce(0, +) / Double(n)
        return Stats(min: sorted[0], median: med, p95: sorted[p95idx], max: sorted[n - 1], mean: mean)
    }

    private func medianOf(_ arr: [Double]) -> Double {
        let sorted = arr.sorted()
        let n      = sorted.count
        guard n > 0 else { return 0 }
        let mid    = n / 2
        return n % 2 == 0 ? (sorted[mid - 1] + sorted[mid]) / 2 : sorted[mid]
    }
}
