package com.cortexswarm.cortexkernel.demo.harness

import com.cortexswarm.cortexkernel.demo.harness.steps.AccumulateMetricsStep
import com.cortexswarm.cortexkernel.demo.harness.steps.BenchGenerateStep
import com.cortexswarm.cortexkernel.demo.harness.steps.MeasurePrefillStep
import com.cortexswarm.cortexkernel.demo.harness.steps.RecordPerfMetricsStep
import com.cortexswarm.cortexkernel.demo.harness.steps.AnswerMcqStep
import com.cortexswarm.cortexkernel.demo.harness.steps.AssertAccuracyAboveStep
import com.cortexswarm.cortexkernel.demo.harness.steps.LoadDatasetStep
import com.cortexswarm.cortexkernel.demo.harness.steps.ScoreAnswerStep
import com.cortexswarm.cortexkernel.demo.harness.steps.AssertBackendAvailableStep
import com.cortexswarm.cortexkernel.demo.harness.steps.AssertBackendUsedStep
import com.cortexswarm.cortexkernel.demo.harness.steps.AssertConstrainedOutputStep
import com.cortexswarm.cortexkernel.demo.harness.steps.AssertContainsStep
import com.cortexswarm.cortexkernel.demo.harness.steps.AssertContextReferenceStep
import com.cortexswarm.cortexkernel.demo.harness.steps.AssertCorrectToolStep
import com.cortexswarm.cortexkernel.demo.harness.steps.AssertFallbackStep
import com.cortexswarm.cortexkernel.demo.harness.steps.AssertFirstChunkMsStep
import com.cortexswarm.cortexkernel.demo.harness.steps.AssertNoSideEffectStep
import com.cortexswarm.cortexkernel.demo.harness.steps.AssertNotEmptyStep
import com.cortexswarm.cortexkernel.demo.harness.steps.AssertToolCallStep
import com.cortexswarm.cortexkernel.demo.harness.steps.CloseConversationStep
import com.cortexswarm.cortexkernel.demo.harness.steps.CreateConversationStep
import com.cortexswarm.cortexkernel.demo.harness.steps.GenerateStep
import com.cortexswarm.cortexkernel.demo.harness.steps.InjectToolFailureStep
import com.cortexswarm.cortexkernel.demo.harness.steps.InjectToolResultStep
import com.cortexswarm.cortexkernel.demo.harness.steps.LoadModelStep
import com.cortexswarm.cortexkernel.demo.harness.steps.RecordBackendMetricsStep
import com.cortexswarm.cortexkernel.demo.harness.steps.RunInferenceStep
import com.cortexswarm.cortexkernel.demo.harness.steps.SelectBackendStep
import com.cortexswarm.cortexkernel.demo.harness.steps.SendMessageStep
import com.cortexswarm.cortexkernel.demo.harness.steps.SendStreamingStep
import com.cortexswarm.cortexkernel.demo.harness.steps.SendWithToolsStep
import com.cortexswarm.cortexkernel.demo.harness.steps.UnloadModelStep
import com.cortexswarm.cortexkernel.demo.harness.steps.ValidateToolCallJsonStep
import com.cortexswarm.cortexkernel.demo.harness.steps.WarmUpStep

object FlowRegistry {

    private val steps = mutableMapOf<String, FlowStep>()

    @Synchronized
    fun register(type: String, step: FlowStep) {
        check(type !in steps) { "FlowRegistry: duplicate registration for '$type'" }
        steps[type] = step
    }

    fun get(type: String): FlowStep =
        steps[type] ?: error(
            "FlowRegistry: unregistered step type '$type'. " +
            "Register it in registerAll() before running flows."
        )

    fun isRegistered(type: String): Boolean = type in steps

    fun registeredTypes(): Set<String> = steps.keys.toSet()

    fun registerAll() {
        val app = AppContextHolder.app
        register("lifecycle.load_model",   LoadModelStep(app))
        register("lifecycle.warm_up",      WarmUpStep(app))
        register("lifecycle.unload_model", UnloadModelStep(app))
        // Epic 4 — AI Connector
        register("connector.create_conversation",       CreateConversationStep())
        register("connector.send_message",              SendMessageStep())
        register("connector.send_streaming",            SendStreamingStep())
        register("connector.generate",                  GenerateStep())
        register("connector.close_conversation",        CloseConversationStep())
        register("connector.assert_not_empty",          AssertNotEmptyStep())
        register("connector.assert_contains",           AssertContainsStep())
        register("connector.assert_first_chunk_ms",     AssertFirstChunkMsStep())
        register("connector.assert_context_reference",  AssertContextReferenceStep())
        register("connector.assert_constrained_output", AssertConstrainedOutputStep())
        // Epic 5 — Hardware Backends
        register("backend.select",                    SelectBackendStep(app))
        register("backend.run_inference",             RunInferenceStep())
        register("backend.record_metrics",            RecordBackendMetricsStep())
        register("backend.accumulate_metrics",        AccumulateMetricsStep())
        register("backend.assert_backend_used",       AssertBackendUsedStep())
        register("backend.assert_backend_available",  AssertBackendAvailableStep(app))
        // Epic 6 — Tool Use
        register("tooluse.send_with_tools",           SendWithToolsStep())
        register("tooluse.inject_tool_result",        InjectToolResultStep())
        register("tooluse.inject_tool_failure",       InjectToolFailureStep())
        register("tooluse.assert_tool_called",        AssertToolCallStep())
        register("tooluse.assert_correct_tool",       AssertCorrectToolStep())
        register("tooluse.assert_fallback",           AssertFallbackStep())
        register("tooluse.assert_no_side_effect",     AssertNoSideEffectStep())
        register("tooluse.validate_tool_call_json",   ValidateToolCallJsonStep())
        // Epic 9 — Accuracy Benchmark
        register("benchmark.load_dataset",          LoadDatasetStep())
        register("benchmark.answer_mcq",            AnswerMcqStep())
        register("benchmark.score_accuracy",        ScoreAnswerStep())
        register("benchmark.assert_accuracy_above", AssertAccuracyAboveStep())
        // Epic 10 — Performance Benchmark
        register("perf.generate",        BenchGenerateStep())
        register("perf.measure_prefill", MeasurePrefillStep())
        register("perf.record_metrics",  RecordPerfMetricsStep())
    }
}
