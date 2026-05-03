package com.cortexswarm.cortexkernel.bench.harness.steps

import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatMessage
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatRole
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPart
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPartType
import com.cortexswarm.cortexkernel.bench.harness.ContextKeys
import com.cortexswarm.cortexkernel.bench.harness.FlowContext
import com.cortexswarm.cortexkernel.bench.harness.FlowStep
import com.cortexswarm.cortexkernel.bench.harness.StepResult

class CreateConversationStep : FlowStep {

    override val name = "connector.create_conversation"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val systemPrompt = params["system_prompt"] as? String
        val maxTokens    = (params["max_tokens"]  as? Number)?.toInt()   ?: 1024
        val temperature  = (params["temperature"] as? Number)?.toFloat() ?: 1.0f

        val history = mutableListOf<ChatMessage>()
        if (systemPrompt != null) {
            val part = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = systemPrompt }
            history.add(ChatMessage(ChatRole.SYSTEM, listOf(part), emptyList(), emptyMap()))
        }

        ctx.data[ContextKeys.HISTORY]           = history
        ctx.data[ContextKeys.CONV_MAX_TOKENS]   = maxTokens
        ctx.data[ContextKeys.CONV_TEMPERATURE]  = temperature

        return StepResult(
            stepName   = "create_conversation",
            stepType   = name,
            durationMs = 0.0,
            passed     = true,
            metadata   = buildMap {
                systemPrompt?.let { put("system_prompt_length", it.length) }
                put("max_tokens", maxTokens)
                put("temperature", temperature)
            }
        )
    }
}
