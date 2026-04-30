// ToolCallData.swift — lightweight value type capturing a single tool call.

struct ToolCallData {
    let id: String
    let name: String
    let arguments: [String: String]
}
