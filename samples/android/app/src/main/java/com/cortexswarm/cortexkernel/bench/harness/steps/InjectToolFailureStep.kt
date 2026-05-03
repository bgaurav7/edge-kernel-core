package com.cortexswarm.cortexkernel.bench.harness.steps

import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatMessage
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatRole
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPart
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPartType
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ExecutionSettings
import com.cortexswarm.com.cortexswarm.cortexkernel.core.FinishReason
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ToolResult
import com.cortexswarm.cortexkernel.bench.harness.ContextKeys
import com.cortexswarm.cortexkernel.bench.harness.EngineHolder
import com.cortexswarm.cortexkernel.bench.harness.FlowContext
import com.cortexswarm.cortexkernel.bench.harness.FlowStep
import com.cortexswarm.cortexkernel.bench.harness.StepResult
import com.cortexswarm.cortexkernel.bench.harness.tooluse.ToolCallData
import com.cortexswarm.cortexkernel.bench.harness.tooluse.ToolCatalog

class InjectToolFailureStep : FlowStep {

    override val name = "tooluse.inject_tool_failure"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val toolCallData = ctx.data[ContextKeys.TOOL_CALL_DATA] as? ToolCallData
            ?: return fail("No pending tool call — run tooluse.send_with_tools first")

        @Suppress("UNCHECKED_CAST")
        val history = ctx.data[ContextKeys.HISTORY] as? MutableList<ChatMessage>
            ?: return fail("No conversation history found")

        val key = ctx.data[ContextKeys.ENGINE_KEY] as? String
            ?: return fail("No engine loaded — run lifecycle.load_model first")
        val engine = EngineHolder.get(key)
            ?: return fail("Engine '$key' not found in EngineHolder")

        val errorMessage = params["error_message"] as? String
            ?: return fail("Missing required param: error_message")

        val resultJson = """{"error": "$errorMessage"}"""

        val emptyPart = ContentPart(ContentPartType.TEXT, emptyMap())
        val toolResult = ToolResult(toolCallData.id, toolCallData.name, resultJson, true)
        history.add(ChatMessage(ChatRole.TOOL, listOf(emptyPart), listOf(toolResult), emptyMap()))

        val maxTokens   = (ctx.data[ContextKeys.CONV_MAX_TOKENS]  as? Int)   ?: 512
        val temperature = (ctx.data[ContextKeys.CONV_TEMPERATURE] as? Float) ?: 0.2f
        val exec        = ExecutionSettings(temperature, maxTokens, 0.95f, emptyList(), 1, emptyList())

        return try {
            val result = engine.runCompletion(history.toList(), exec)

            if (result.finishReason == FinishReason.TOOL_CALL && result.toolCalls.isNotEmpty()) {
                // Chained tool call after failure
                val nextEmptyPart = ContentPart(ContentPartType.TEXT, emptyMap())
                history.add(
                    ChatMessage(ChatRole.ASSISTANT, listOf(nextEmptyPart), emptyList(), result.metadata)
                )

                val nextCall = result.toolCalls.first()
                ctx.data[ContextKeys.TOOL_CALL_DATA] = ToolCallData(
                    id        = nextCall.id,
                    name      = nextCall.name,
                    arguments = nextCall.arguments
                )
                ctx.data[ContextKeys.TOOL_CALL_COUNT] = result.toolCalls.size

                StepResult(
                    stepName   = "inject_tool_failure",
                    stepType   = name,
                    durationMs = 0.0,
                    passed     = true,
                    metadata   = mapOf(
                        "failure_injected" to true,
                        "chained"          to true,
                        "next_tool_name"   to nextCall.name
                    )
                )
            } else {
                // Model responded with fallback text after failure
                val responseText = result.text.trim()
                val assistPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = responseText }
                history.add(ChatMessage(ChatRole.ASSISTANT, listOf(assistPart), emptyList(), emptyMap()))

                ctx.data[ContextKeys.LAST_RESPONSE] = responseText
                ctx.data.remove(ContextKeys.TOOL_CALL_DATA)

                StepResult(
                    stepName   = "inject_tool_failure",
                    stepType   = name,
                    durationMs = 0.0,
                    passed     = true,
                    metadata   = mapOf(
                        "failure_injected" to true,
                        "chained"          to false,
                        "response_length"  to responseText.length
                    )
                )
            }
        } catch (e: Throwable) {
            fail(e.message ?: "Unknown error in inject_tool_failure")
        }
    }

    private fun fail(msg: String) = StepResult(
        stepName   = "inject_tool_failure",
        stepType   = name,
        durationMs = 0.0,
        passed     = false,
        error      = msg
    )
}
