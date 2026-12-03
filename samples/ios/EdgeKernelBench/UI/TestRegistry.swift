struct TestRegistry {

    static let all: [any BaseTest] = [
        ModelLifecycleTest(),
        ConnectorTest(),
        BackendTest(),
        ToolUseTest(),
        AccuracyTest(),
        PerformanceBenchTest(),
        EdgeMMEvalTest(),
        // MemoryTest(),      ← added by future epic
    ]

    static func find(_ id: String) -> (any BaseTest)? {
        all.first { $0.id == id }
    }
}
