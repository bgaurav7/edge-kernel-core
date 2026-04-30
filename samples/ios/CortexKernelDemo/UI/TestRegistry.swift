struct TestRegistry {

    static let all: [any SampleTest] = [
        ModelLifecycleTest(),
        StubTest(),
        // ConnectorTest(),   ← added by Epic 4
        // MemoryTest(),      ← added by future epic
    ]

    static func find(_ id: String) -> (any SampleTest)? {
        all.first { $0.id == id }
    }
}
