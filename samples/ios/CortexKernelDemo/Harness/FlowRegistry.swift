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
        register("lifecycle.load_model",   LoadModelStep())
        register("lifecycle.warm_up",      WarmUpStep())
        register("lifecycle.unload_model", UnloadModelStep())
        // Epic 4 — AI Connector
        register("connector.create_conversation",    CreateConversationStep())
        register("connector.send_message",           SendMessageStep())
        register("connector.send_streaming",         SendStreamingStep())
        register("connector.generate",               GenerateStep())
        register("connector.close_conversation",     CloseConversationStep())
        register("connector.assert_not_empty",       AssertNotEmptyStep())
        register("connector.assert_contains",        AssertContainsStep())
        register("connector.assert_first_chunk_ms",  AssertFirstChunkMsStep())
        register("connector.assert_context_reference", AssertContextReferenceStep())
        register("connector.assert_constrained_output", AssertConstrainedOutputStep())
        // Epic 5 — Hardware Backends
        register("backend.select",                   SelectBackendStep())
        register("backend.run_inference",            RunInferenceStep())
        register("backend.record_metrics",           RecordBackendMetricsStep())
        register("backend.accumulate_metrics",       AccumulateMetricsStep())
        register("backend.assert_backend_used",      AssertBackendUsedStep())
        register("backend.assert_backend_available", AssertBackendAvailableStep())
        // Epic 6 — Tool Use
        register("tooluse.send_with_tools",          SendWithToolsStep())
        register("tooluse.inject_tool_result",       InjectToolResultStep())
        register("tooluse.inject_tool_failure",      InjectToolFailureStep())
        register("tooluse.assert_tool_called",       AssertToolCallStep())
        register("tooluse.assert_correct_tool",      AssertCorrectToolStep())
        register("tooluse.assert_fallback",          AssertFallbackStep())
        register("tooluse.assert_no_side_effect",    AssertNoSideEffectStep())
        register("tooluse.validate_tool_call_json",  ValidateToolCallJsonStep())
        // Epic 9 — Accuracy Benchmark
        register("benchmark.load_dataset",           LoadDatasetStep())
        register("benchmark.answer_mcq",             AnswerMcqStep())
        register("benchmark.score_accuracy",         ScoreAnswerStep())
        register("benchmark.assert_accuracy_above",  AssertAccuracyAboveStep())
        // Epic 10 — Performance Benchmark
        register("perf.generate",                    BenchGenerateStep())
        register("perf.measure_prefill",             MeasurePrefillStep())
        register("perf.record_metrics",              RecordPerfMetricsStep())
    }
}
