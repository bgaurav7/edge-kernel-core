package io.github.bgaurav7.litekernel.bench.harness

object ContextKeys {
    const val HISTORY            = "history"
    const val LAST_RESPONSE      = "last_response"
    const val LAST_TTFT_MS       = "last_ttft_ms"
    const val LAST_TOKEN_COUNT   = "last_token_count"
    const val LAST_TOTAL_MS      = "last_total_ms"
    const val CONV_MAX_TOKENS    = "conv_max_tokens"
    const val CONV_TEMPERATURE   = "conv_temperature"
    const val STREAMING_FIRST_CHUNK_MS = "streaming_first_chunk_ms"
    // Engine
    const val ENGINE_KEY         = "engine_key"
    const val ENGINE_PATH        = "engine_path"
    // Epic 6 — Tool Use
    const val TOOL_CALL_DATA    = "tool_call_data"
    const val TOOL_RESULT       = "tool_result"
    const val TOOL_CALL_COUNT   = "tool_call_count"
    const val SIDE_EFFECT_FLAG  = "side_effect_flag"
    // Epic 9 — Accuracy Benchmark
    const val MMLU_DATASET         = "mmlu_dataset"
    const val QUESTION_RESULTS     = "question_results"
    const val CORRECT_COUNT        = "correct_count"
    const val TOTAL_COUNT          = "total_count"
    const val RUNNING_ACCURACY     = "running_accuracy"
    const val LAST_QUESTION_RESULT = "last_question_result"
    // Epic 10 — Performance Benchmark
    const val BENCH_ACCUMULATOR      = "bench_accumulator"
    const val PREFILL_MS             = "prefill_ms"
    const val PREFILL_MS_PER_TOKEN   = "prefill_ms_per_token"
    // Epic 5 — Backend Benchmark
    const val BACKEND_METRICS        = "backend_metrics"
    // EdgeMMEval
    const val EDGEMM_DATASET         = "edgemm_dataset"
    const val EDGEMM_RESULTS         = "edgemm_results"
    const val EDGEMM_CURRENT_IDX     = "edgemm_current_idx"
    const val EDGEMM_MODALITY_STATS  = "edgemm_modality_stats"
}
