import SwiftUI

struct StubTest: SampleTest {
    let id = "stub"
    let name = "Stub Test"
    let description = "Development stub — remove before Epic 3"
    let tags: [TestTag] = [.manual, .auto, .bench]
    let options: [TestOption] = [
        TestOption(key: "backend", label: "Backend",
                   choices: ["cpu", "gpu"], defaultValue: "cpu")
    ]

    func preflight(
        config: ResolvedConfig,
        onProgress: @Sendable @escaping (PreflightResult) -> Void
    ) async -> PreflightResult {
        onProgress(.checking("Checking stub…"))
        try? await Task.sleep(for: .milliseconds(500))
        return .ready
    }

    @MainActor func manualScreen(config: ResolvedConfig) -> AnyView {
        AnyView(Text("Stub manual screen — \(config.model)")
            .frame(maxWidth: .infinity, maxHeight: .infinity))
    }

    func flowFiles() -> [String] { ["stub_auto.json", "stub_bench.json"] }
}
