// ValidateToolCallJsonStep.swift — asserts that required argument keys are present in the tool call.

import Foundation

struct ValidateToolCallJsonStep: FlowStep {

    let name = "tooluse.validate_tool_call_json"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        guard let callData = ctx.data[ContextKeys.toolCallData] as? ToolCallData else {
            return StepResult(stepName: "validate_tool_call_json", stepType: name,
                              durationMs: 0, passed: false,
                              error: "No pending tool call in context", metadata: [:])
        }
        guard let requiredStr = params["required_args"] as? String else {
            return StepResult(stepName: "validate_tool_call_json", stepType: name,
                              durationMs: 0, passed: false,
                              error: "Missing required param: required_args", metadata: [:])
        }

        let required = requiredStr.split(separator: ",").map {
            $0.trimmingCharacters(in: .whitespaces)
        }
        let missing = required.filter { callData.arguments[$0] == nil }
        let passed  = missing.isEmpty

        return StepResult(
            stepName:   "validate_tool_call_json",
            stepType:   name,
            durationMs: 0,
            passed:     passed,
            error:      passed ? nil : "Missing required args: \(missing.joined(separator: ", "))",
            metadata: [
                "required_args": required.joined(separator: ","),
                "missing_args":  missing.joined(separator: ","),
                "tool_name":     callData.name
            ]
        )
    }
}
