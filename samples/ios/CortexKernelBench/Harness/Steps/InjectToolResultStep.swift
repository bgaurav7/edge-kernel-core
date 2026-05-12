// InjectToolResultStep.swift — injects a tool result and gets the model's next response.

@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import QuartzCore

struct InjectToolResultStep: FlowStep {

    let name = "tooluse.inject_tool_result"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        guard let callData = ctx.data[ContextKeys.toolCallData] as? ToolCallData else {
            return fail("No pending tool call — run tooluse.send_with_tools first")
        }
        guard let key = ctx.data[ContextKeys.engineKey] as? String else {
            return fail("No engine loaded — run lifecycle.load_model first")
        }
        guard let engine = EngineHolder.shared.get(key: key) else {
            return fail("Engine '\(key)' not found in EngineHolder")
        }

        var snapshot = ctx.data[ContextKeys.history] as? [ChatMessage] ?? []

        let resultJson: String
        if let custom = params["result_json"] as? String {
            resultJson = custom
        } else {
            resultJson = ToolCatalog.fakeResult(name: callData.name, arguments: callData.arguments)
        }

        let toolResult   = ToolResult(callId: callData.id, name: callData.name, result: resultJson, isError: false)
        let resultPart   = ContentPart(type: .text, text: "", metadata: [:])
        let toolMsg      = ChatMessage(role: .tool, parts: [resultPart], toolResults: [toolResult], metadata: [:])
        snapshot.append(toolMsg)

        let maxTokens   = ctx.data[ContextKeys.convMaxTokens]   as? Int    ?? 512
        let temperature = ctx.data[ContextKeys.convTemperature] as? Double ?? 0.2

        let exec = ExecutionSettings(
            temperature:         Float(temperature),
            maxTokens:           Int32(maxTokens),
            topP:                0.95,
            stopSequences:       [],
            candidateCount:      1,
            tools:               [],
            toolChoice:          nil,
            constrainedDecoding: nil
        )

        let t0      = CACurrentMediaTime()
        let result  = engine.runCompletion(history: snapshot, settings: exec)
        let elapsed = (CACurrentMediaTime() - t0) * 1_000

        if result.finishReason == .toolCall, !result.toolCalls.isEmpty {
            // Chained tool call
            let nextCall = result.toolCalls[0]
            let assistMetaPart = ContentPart(type: .text, text: "", metadata: [:])
            snapshot.append(ChatMessage(role: .assistant, parts: [assistMetaPart], toolResults: [], metadata: result.metadata))
            ctx.data[ContextKeys.history]      = snapshot
            ctx.data[ContextKeys.toolCallData] = ToolCallData(id: nextCall.id, name: nextCall.name, arguments: nextCall.arguments)
            ctx.data[ContextKeys.toolCallCount] = result.toolCalls.count
            return StepResult(
                stepName:   "inject_tool_result",
                stepType:   name,
                durationMs: elapsed,
                passed:     true,
                error:      nil,
                metadata: ["chained_tool_call": true, "tool_name": nextCall.name]
            )
        }

        let text = result.text.trimmingCharacters(in: .whitespacesAndNewlines)
        let assistPart = ContentPart(type: .text, text: text, metadata: [:])
        snapshot.append(ChatMessage(role: .assistant, parts: [assistPart], toolResults: [], metadata: [:]))
        ctx.data[ContextKeys.history]     = snapshot
        ctx.data[ContextKeys.lastResponse] = text
        ctx.data.removeValue(forKey: ContextKeys.toolCallData)

        return StepResult(
            stepName:   "inject_tool_result",
            stepType:   name,
            durationMs: elapsed,
            passed:     true,
            error:      nil,
            metadata: ["response_length": text.count, "chained_tool_call": false]
        )
    }

    private func fail(_ msg: String) -> StepResult {
        StepResult(stepName: "inject_tool_result", stepType: name,
                   durationMs: 0, passed: false, error: msg, metadata: [:])
    }
}
