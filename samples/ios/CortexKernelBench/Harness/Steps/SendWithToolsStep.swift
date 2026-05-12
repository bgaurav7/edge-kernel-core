// SendWithToolsStep.swift — sends a user message with tool definitions attached.

@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import QuartzCore

struct SendWithToolsStep: FlowStep {

    let name = "tooluse.send_with_tools"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        guard let key = ctx.data[ContextKeys.engineKey] as? String else {
            return fail("No engine loaded — run lifecycle.load_model first")
        }
        guard let engine = EngineHolder.shared.get(key: key) else {
            return fail("Engine '\(key)' not found in EngineHolder")
        }
        guard let prompt = params["prompt"] as? String else {
            return fail("Missing required param: prompt")
        }
        guard let toolsParam = params["tools"] as? String else {
            return fail("Missing required param: tools")
        }

        let toolNames = toolsParam.split(separator: ",").map { String($0) }
        let tools     = ToolCatalog.toolsFor(names: toolNames)

        // Build snapshot of history (or start fresh)
        var snapshot = ctx.data[ContextKeys.history] as? [ChatMessage] ?? []

        // Optionally prepend system message if history is empty
        if snapshot.isEmpty, let system = params["system"] as? String {
            let part = ContentPart(type: .text, text: system, metadata: [:])
            snapshot.append(ChatMessage(role: .system, parts: [part], toolResults: [], metadata: [:]))
        }

        let userPart = ContentPart(type: .text, text: prompt, metadata: [:])
        snapshot.append(ChatMessage(role: .user, parts: [userPart], toolResults: [], metadata: [:]))

        let maxTokens   = ctx.data[ContextKeys.convMaxTokens]   as? Int    ?? 512
        let temperature = ctx.data[ContextKeys.convTemperature] as? Double ?? 0.2

        let exec = ExecutionSettings(
            temperature:         Float(temperature),
            maxTokens:           Int32(maxTokens),
            topP:                0.95,
            stopSequences:       [],
            candidateCount:      1,
            tools:               tools,
            toolChoice:          nil,
            constrainedDecoding: nil
        )

        let t0     = CACurrentMediaTime()
        let result = engine.runCompletion(history: snapshot, settings: exec)
        let elapsed = (CACurrentMediaTime() - t0) * 1_000

        // No tool call — treat as normal text response
        guard result.finishReason == .toolCall, !result.toolCalls.isEmpty else {
            let text = result.text.trimmingCharacters(in: .whitespacesAndNewlines)
            let assistPart = ContentPart(type: .text, text: text, metadata: [:])
            snapshot.append(ChatMessage(role: .assistant, parts: [assistPart], toolResults: [], metadata: [:]))
            ctx.data[ContextKeys.history]     = snapshot
            ctx.data[ContextKeys.lastResponse] = text
            ctx.data[ContextKeys.toolCallCount] = 0
            // Clear any stale tool call data
            ctx.data.removeValue(forKey: ContextKeys.toolCallData)
            return StepResult(
                stepName:   "send_with_tools",
                stepType:   name,
                durationMs: elapsed,
                passed:     true,
                error:      nil,
                metadata: ["tool_called": false, "response_length": text.count]
            )
        }

        // Tool call requested — capture first call
        let firstCall = result.toolCalls[0]

        // Append assistant metadata (tool call) turn
        let assistMetaPart = ContentPart(type: .text, text: "", metadata: [:])
        snapshot.append(ChatMessage(role: .assistant, parts: [assistMetaPart], toolResults: [], metadata: result.metadata))
        ctx.data[ContextKeys.history]       = snapshot
        ctx.data[ContextKeys.toolCallData]  = ToolCallData(id: firstCall.id, name: firstCall.name, arguments: firstCall.arguments)
        ctx.data[ContextKeys.toolCallCount] = result.toolCalls.count

        return StepResult(
            stepName:   "send_with_tools",
            stepType:   name,
            durationMs: elapsed,
            passed:     true,
            error:      nil,
            metadata: [
                "tool_called": true,
                "tool_name":   firstCall.name,
                "tool_count":  result.toolCalls.count
            ]
        )
    }

    private func fail(_ msg: String) -> StepResult {
        StepResult(stepName: "send_with_tools", stepType: name,
                   durationMs: 0, passed: false, error: msg, metadata: [:])
    }
}
