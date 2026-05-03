package com.cortexswarm.cortexkernel.bench.harness.steps

import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatMessage
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatRole
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPart
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPartType
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ExecutionSettings
import com.cortexswarm.com.cortexswarm.cortexkernel.core.FinishReason
import com.cortexswarm.cortexkernel.bench.harness.ContextKeys
import com.cortexswarm.cortexkernel.bench.harness.EngineHolder
import com.cortexswarm.cortexkernel.bench.harness.FlowContext
import com.cortexswarm.cortexkernel.bench.harness.FlowStep
import com.cortexswarm.cortexkernel.bench.harness.StepResult
import com.cortexswarm.cortexkernel.bench.harness.tooluse.ToolCallData
import com.cortexswarm.cortexkernel.bench.harness.tooluse.ToolCatalog

class SendWithToolsStep : FlowStep {

    override val name = "tooluse.send_with_tools"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val key = ctx.data[ContextKeys.ENGINE_KEY] as? String
            ?: return fail("No engine loaded — run lifecycle.load_model first")
        val engine = EngineHolder.get(key)
            ?: return fail("Engine '$key' not found in EngineHolder")

        val prompt = params["prompt"] as? String
            ?: return fail("Missing required param: prompt")
        val toolsParam = params["tools"] as? String
            ?: return fail("Missing required param: tools")
        val systemPrompt = params["system"] as? String

        val toolNames = toolsParam.split(",").map { it.trim() }.filter { it.isNotEmpty() }

        @Suppress("UNCHECKED_CAST")
        val history = (ctx.data[ContextKeys.HISTORY] as? MutableList<ChatMessage>)
            ?: mutableListOf<ChatMessage>().also { ctx.data[ContextKeys.HISTORY] = it }

        // Prepend system message if provided and history is empty
        if (systemPrompt != null && history.isEmpty()) {
            val sysPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = systemPrompt }
            history.add(ChatMessage(ChatRole.SYSTEM, listOf(sysPart), emptyList(), emptyMap()))
        }

        val userPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = prompt }
        history.add(ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap()))

        val maxTokens   = (ctx.data[ContextKeys.CONV_MAX_TOKENS]  as? Int)   ?: 512
        val temperature = (ctx.data[ContextKeys.CONV_TEMPERATURE] as? Float) ?: 0.2f
        val tools       = ToolCatalog.toolsFor(toolNames)
        val exec        = ExecutionSettings(temperature, maxTokens, 0.95f, emptyList(), 1, tools)

        return try {
            val result = engine.runCompletion(history.toList(), exec)

            if (result.finishReason != FinishReason.TOOL_CALL || result.toolCalls.isEmpty()) {
                // Model responded with text — no tool call
                val responseText = result.text.trim()
                val assistPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = responseText }
                history.add(ChatMessage(ChatRole.ASSISTANT, listOf(assistPart), emptyList(), emptyMap()))

                ctx.data[ContextKeys.LAST_RESPONSE]  = responseText
                ctx.data[ContextKeys.TOOL_CALL_COUNT] = 0

                StepResult(
                    stepName   = "send_with_tools",
                    stepType   = name,
                    durationMs = 0.0,
                    passed     = true,
                    metadata   = mapOf(
                        "response_length" to responseText.length,
                        "tool_called"     to false
                    )
                )
            } else {
                // Model called a tool
                val emptyPart = ContentPart(ContentPartType.TEXT, emptyMap())
                history.add(
                    ChatMessage(ChatRole.ASSISTANT, listOf(emptyPart), emptyList(), result.metadata)
                )

                val firstCall = result.toolCalls.first()
                val toolCallData = ToolCallData(
                    id        = firstCall.id,
                    name      = firstCall.name,
                    arguments = firstCall.arguments
                )
                ctx.data[ContextKeys.TOOL_CALL_DATA]  = toolCallData
                ctx.data[ContextKeys.TOOL_CALL_COUNT] = result.toolCalls.size

                StepResult(
                    stepName   = "send_with_tools",
                    stepType   = name,
                    durationMs = 0.0,
                    passed     = true,
                    metadata   = mapOf(
                        "tool_name"       to firstCall.name,
                        "tool_call_count" to result.toolCalls.size,
                        "tool_called"     to true
                    )
                )
            }
        } catch (e: Throwable) {
            fail(e.message ?: "Unknown error in send_with_tools")
        }
    }

    private fun fail(msg: String) = StepResult(
        stepName   = "send_with_tools",
        stepType   = name,
        durationMs = 0.0,
        passed     = false,
        error      = msg
    )
}
