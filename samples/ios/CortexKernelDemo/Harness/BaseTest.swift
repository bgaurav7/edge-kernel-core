import SwiftUI

protocol BaseTest: Sendable {
    var id: String          { get }
    var name: String        { get }
    var description: String { get }
    var tags: [TestTag]     { get }
    var options: [TestOption] { get }

    func preflight(
        config: ResolvedConfig,
        onProgress: @Sendable @escaping (PreflightResult) -> Void
    ) async -> PreflightResult

    @MainActor func manualScreen(config: ResolvedConfig) -> AnyView

    func flowFiles() -> [String]

    func registerSteps() async
}

extension BaseTest {
    func registerSteps() async {}
}

enum TestTag: String, Sendable { case manual, auto, bench }

struct TestOption: Sendable {
    let key: String
    let label: String
    let choices: [String]
    let defaultValue: String
}

enum PreflightResult: Sendable {
    case idle
    case checking(String)
    case ready
    case error(String)
}
