import SwiftUI

struct PerformanceBenchTest: BaseTest {
    let id          = "perf_bench"
    let name        = "Performance Benchmark"
    let description = "TTFT, decode throughput, prefill latency, and memory delta"
    let tags: [TestTag] = [.bench]

    var options: [TestOption] {
        let models = ModelPathResolver.listModels()
        return [
        TestOption(
            key: "model",
            label: "Model",
            choices: models,
            defaultValue: models.first ?? ModelCatalog.gemma4E2b.relativePath
        ),
        TestOption(
            key: "backend",
            label: "Backend",
            choices: ["auto", "cpu", "gpu", "npu"],
            defaultValue: "auto"
        )
        ]
    }

    func preflight(
        config: ResolvedConfig,
        onProgress: @Sendable @escaping (PreflightResult) -> Void
    ) async -> PreflightResult {
        onProgress(.checking("Checking model file…"))
        let rel = config.model == "default" ? "litertlm/gemma-4-E2B-it.litertlm" : config.model
        return ModelPathResolver.exists(rel)
            ? .ready
            : .error("Model not found: \(ModelPathResolver.resolve(rel))")
    }

    @MainActor
    func manualScreen(config: ResolvedConfig) -> AnyView {
        AnyView(PerfBenchScreen(config: config))
    }

    func flowFiles() -> [String] { ["perf_token_gen.json", "perf_token_gen_long.json"] }

    func registerSteps() async {
        let r = FlowRegistry.shared
        await r.register("perf.generate",       BenchGenerateStep())
        await r.register("perf.measure_prefill", MeasurePrefillStep())
        await r.register("perf.record_metrics",  RecordPerfMetricsStep())
    }
}
