package io.github.bgaurav7.edgekernel.bench.harness.steps

import io.github.bgaurav7.edgekernel.core.ai.ChatMessage
import io.github.bgaurav7.edgekernel.core.ai.ChatRole
import io.github.bgaurav7.edgekernel.core.ai.ContentPart
import io.github.bgaurav7.edgekernel.core.ai.ContentPartType
import io.github.bgaurav7.edgekernel.bench.harness.ContextKeys
import io.github.bgaurav7.edgekernel.bench.harness.FlowContext
import io.github.bgaurav7.edgekernel.bench.harness.FlowStep
import io.github.bgaurav7.edgekernel.bench.harness.StepResult

class CreateConversationStep : FlowStep {

    override val name = "connector.create_conversation"

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val systemPrompt = params["system_prompt"] as? String
        val maxTokens    = (params["max_tokens"]  as? Number)?.toInt()   ?: 1024
        val temperature  = (params["temperature"] as? Number)?.toFloat() ?: 1.0f

        val history = mutableListOf<ChatMessage>()
        if (systemPrompt != null) {
            val part = ContentPart(ContentPartType.TEXT).also { it.text = systemPrompt }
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
