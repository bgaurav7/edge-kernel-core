struct TestRegistry {

    static let all: [any SampleTest] = [
        ModelLifecycleTest(),
        ConnectorTest(),
        BackendTest(),
        // MemoryTest(),      ← added by future epic
    ]

    static func find(_ id: String) -> (any SampleTest)? {
        all.first { $0.id == id }
    }
}
