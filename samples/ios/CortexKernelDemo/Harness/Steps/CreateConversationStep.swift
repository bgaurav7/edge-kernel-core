@preconcurrency import CortexKernelCore
import Foundation

struct CreateConversationStep: FlowStep {

    let name = "connector.create_conversation"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let systemPrompt = params["system_prompt"] as? String
        let maxTokens    = params["max_tokens"]  as? Int    ?? 1024
        let temperature  = params["temperature"] as? Double ?? 1.0

        var history = [ChatMessage]()
        if let sp = systemPrompt {
            let part = ContentPart(type: .text, text: sp, metadata: [:])
            history.append(ChatMessage(role: .system, parts: [part], toolResults: [], metadata: [:]))
        }

        ctx.data[ContextKeys.history]         = history
        ctx.data[ContextKeys.convMaxTokens]   = maxTokens
        ctx.data[ContextKeys.convTemperature] = temperature

        var meta: [String: Any] = [
            "max_tokens":  maxTokens,
            "temperature": temperature
        ]
        if let sp = systemPrompt { meta["system_prompt_length"] = sp.count }

        return StepResult(
            stepName:   "create_conversation",
            stepType:   name,
            durationMs: 0,
            passed:     true,
            error:      nil,
            metadata:   meta
        )
    }
}
