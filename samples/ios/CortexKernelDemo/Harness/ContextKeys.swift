enum ContextKeys {
    static let history              = "history"
    // Engine
    static let engineKey            = "engine_key"
    static let enginePath           = "engine_path"
    static let lastResponse         = "last_response"
    static let lastTtftMs           = "last_ttft_ms"
    static let lastTokenCount       = "last_token_count"
    static let lastTotalMs          = "last_total_ms"
    static let convMaxTokens        = "conv_max_tokens"
    static let convTemperature      = "conv_temperature"
    static let streamingFirstChunkMs = "streaming_first_chunk_ms"
    // Epic 6 — Tool Use
    static let toolCallData         = "tool_call_data"
    static let toolResult           = "tool_result"
    static let toolCallCount        = "tool_call_count"
    static let sideEffectFlag       = "side_effect_flag"
    // Epic 9 — Accuracy Benchmark
    static let mmluDataset         = "mmlu_dataset"
    static let questionResults     = "question_results"
    static let correctCount        = "correct_count"
    static let totalCount          = "total_count"
    static let runningAccuracy     = "running_accuracy"
    static let lastQuestionResult  = "last_question_result"
    // Epic 10 — Performance Benchmark
    static let benchAccumulator       = "bench_accumulator"
    static let benchPrefillMs         = "prefill_ms"
    static let benchPrefillMsPerToken = "prefill_ms_per_token"
    static let perfReport             = "perf_report"
    // Epic 5 — Backend Benchmark
    static let backendMetrics         = "backend_metrics"
    // Dynamic key helper: "bench_metrics_<backend>" — used by AccumulateMetricsStep
    static func benchMetricsKey(backend: String) -> String { "bench_metrics_\(backend)" }
    // EdgeMMEval
    static let edgemmDataset          = "edgemm_dataset"
    static let edgemmResults          = "edgemm_results"
    static let edgemmCurrentIdx       = "edgemm_current_idx"
    static let edgemmModalityStats    = "edgemm_modality_stats"
}
