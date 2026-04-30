enum BenchPrompts {
    static let short = "Explain the water cycle in detail."
    static let long  = """
        You are a senior software engineer. Write a detailed technical design document for a \
        distributed rate-limiter service that operates at 100k RPS. Cover: architecture, \
        data structures, failure modes, consistency guarantees, and monitoring strategy. \
        Be thorough.
        """

    static func approxTokens(_ text: String) -> Int {
        max(1, text.split(separator: " ").count * 4 / 3)
    }
}
