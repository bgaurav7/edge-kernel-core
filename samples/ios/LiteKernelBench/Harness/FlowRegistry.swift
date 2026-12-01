// FlowRegistry.swift — string → FlowStep map; registered once at app startup.

actor FlowRegistry {

    static let shared = FlowRegistry()
    private var steps: [String: any FlowStep] = [:]

    private init() {}

    func register(_ type: String, _ step: any FlowStep) {
        precondition(steps[type] == nil,
            "FlowRegistry: duplicate registration for '\(type)'")
        steps[type] = step
    }

    func get(_ type: String) -> (any FlowStep)? {
        steps[type]
    }

    func isRegistered(_ type: String) -> Bool { steps[type] != nil }

    func registeredTypes() -> Set<String> { Set(steps.keys) }

    func registerAll() async {
        // Lifecycle steps are shared by all tests
        register("lifecycle.load_model",   LoadModelStep())
        register("lifecycle.warm_up",      WarmUpStep())
        register("lifecycle.unload_model", UnloadModelStep())
        // Each test registers its own epic steps
        for test in TestRegistry.all {
            await test.registerSteps()
        }
    }
}
