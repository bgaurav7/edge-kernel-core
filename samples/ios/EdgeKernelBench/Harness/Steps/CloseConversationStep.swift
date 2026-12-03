import Foundation

struct CloseConversationStep: FlowStep {
    let name = "connector.close_conversation"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        let hadHistory = ctx.data[ContextKeys.history] != nil
        ctx.data.removeValue(forKey: ContextKeys.history)
        ctx.data.removeValue(forKey: ContextKeys.convMaxTokens)
        ctx.data.removeValue(forKey: ContextKeys.convTemperature)
        ctx.data.removeValue(forKey: ContextKeys.lastResponse)
        ctx.data.removeValue(forKey: ContextKeys.lastTtftMs)
        ctx.data.removeValue(forKey: ContextKeys.lastTokenCount)
        ctx.data.removeValue(forKey: ContextKeys.lastTotalMs)
        ctx.data.removeValue(forKey: ContextKeys.streamingFirstChunkMs)
        return StepResult(
            stepName:   "close_conversation",
            stepType:   name,
            durationMs: 0,
            passed:     true,
            error:      nil,
            metadata:   ["had_history": hadHistory]
        )
    }
}
