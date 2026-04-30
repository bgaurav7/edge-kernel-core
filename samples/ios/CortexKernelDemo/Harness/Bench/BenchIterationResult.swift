struct BenchIterationResult: Identifiable {
    let id: Int
    let isWarmup: Bool
    let ttftMs: Double
    let totalMs: Double
    let tokenCount: Int
    let memDeltaMb: Double

    var tokensPerSec: Double {
        let decodeMs = totalMs - max(0, ttftMs)
        return decodeMs > 0 ? Double(tokenCount) * 1_000 / decodeMs : 0
    }
}
