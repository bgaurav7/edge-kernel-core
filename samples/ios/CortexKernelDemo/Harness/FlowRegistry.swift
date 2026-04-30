// FlowRegistry.swift — string → FlowStep map; registered once at app startup.

final class FlowRegistry {

    static let shared = FlowRegistry()
    private var steps: [String: any FlowStep] = [:]

    private init() {}

    func register(_ type: String, _ step: any FlowStep) {
        precondition(steps[type] == nil,
            "FlowRegistry: duplicate registration for '\(type)'")
        steps[type] = step
    }

    func get(_ type: String) -> any FlowStep {
        guard let step = steps[type] else {
            fatalError(
                "FlowRegistry: unregistered step type '\(type)'. " +
                "Register it in registerAll() before running flows."
            )
        }
        return step
    }

    func isRegistered(_ type: String) -> Bool { steps[type] != nil }

    func registeredTypes() -> Set<String> { Set(steps.keys) }

    func registerAll() {
        // Empty until Epic 3 delivers step implementations.
        // Each epic adds registrations here:
        //   register("connector.send_message", SendMessageStep())
    }
}
