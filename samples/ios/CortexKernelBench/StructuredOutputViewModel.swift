//
//  StructuredOutputViewModel.swift
//  CortexKernelDemo
//
//  Demonstrates constrained decoding (Epic E6): forces the model to emit valid
//  JSON matching a JSON Schema on every call. runCompletion is blocking —
//  called on a background Task; all @Published mutations are dispatched to MainActor.
//

@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import Foundation

private let kModelRelativePath = "litertlm/gemma-4-E2B-it.litertlm"

// MARK: - Presets

struct SchemaPreset: Identifiable {
    let id = UUID()
    let name: String
    let schema: String
    let examplePrompt: String
}

let kSchemaPresets: [SchemaPreset] = [
    SchemaPreset(
        name: "Person",
        schema: #"{"type":"object","properties":{"name":{"type":"string"},"age":{"type":"integer"},"city":{"type":"string"}},"required":["name","age","city"]}"#,
        examplePrompt: "Give me a fictional person's name, age, and city."
    ),
    SchemaPreset(
        name: "Product",
        schema: #"{"type":"object","properties":{"product":{"type":"string"},"price":{"type":"number"},"in_stock":{"type":"boolean"}},"required":["product","price","in_stock"]}"#,
        examplePrompt: "Describe a laptop product with a realistic price."
    ),
    SchemaPreset(
        name: "Weather",
        schema: #"{"type":"object","properties":{"location":{"type":"string"},"temp_celsius":{"type":"integer"},"condition":{"type":"string"}},"required":["location","temp_celsius","condition"]}"#,
        examplePrompt: "What is the weather like in Tokyo today?"
    ),
]

// MARK: - Test Cases

private struct ConstraintTestCase {
    let name: String
    let constraintType: ConstraintType
    let schema: String
    let prompt: String
    let validate: @Sendable (String) -> (passed: Bool, reason: String?)
}

private let kConstraintTestCases: [ConstraintTestCase] = [
    ConstraintTestCase(
        name: "JSON: Person object",
        constraintType: .jsonSchema,
        schema: #"{"type":"object","properties":{"name":{"type":"string"},"age":{"type":"integer"},"city":{"type":"string"}},"required":["name","age","city"]}"#,
        prompt: "Give me a fictional person's name, age, and city.",
        validate: { text in
            guard let data = text.data(using: .utf8),
                  let obj = try? JSONSerialization.jsonObject(with: data) as? [String: Any]
            else { return (false, "Not valid JSON object") }
            guard obj["name"] != nil, obj["age"] != nil, obj["city"] != nil
            else { return (false, "Missing required keys: name, age, city") }
            return (true, nil)
        }
    ),
    ConstraintTestCase(
        name: "JSON: Enum field",
        constraintType: .jsonSchema,
        schema: #"{"type":"object","properties":{"direction":{"type":"string","enum":["north","south","east","west"]},"steps":{"type":"integer"}},"required":["direction","steps"]}"#,
        prompt: "Give me a compass direction and steps.",
        validate: { text in
            guard let data = text.data(using: .utf8),
                  let obj = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
                  let direction = obj["direction"] as? String
            else { return (false, "Not valid JSON object with direction field") }
            let valid = ["north", "south", "east", "west"]
            guard valid.contains(direction)
            else { return (false, "direction '\(direction)' not in [north, south, east, west]") }
            return (true, nil)
        }
    ),
    ConstraintTestCase(
        name: "JSON: additionalProperties false",
        constraintType: .jsonSchema,
        schema: #"{"type":"object","properties":{"city":{"type":"string"},"country":{"type":"string"}},"required":["city","country"],"additionalProperties":false}"#,
        prompt: "Name a capital city with city, country, population, and continent.",
        validate: { text in
            guard let data = text.data(using: .utf8),
                  let obj = try? JSONSerialization.jsonObject(with: data) as? [String: Any]
            else { return (false, "Not valid JSON object") }
            let extraKeys = obj.keys.filter { $0 != "city" && $0 != "country" }
            guard extraKeys.isEmpty
            else { return (false, "Extra keys not allowed: \(extraKeys.joined(separator: ", "))") }
            return (true, nil)
        }
    ),
    ConstraintTestCase(
        name: "JSON: Array minItems",
        constraintType: .jsonSchema,
        schema: #"{"type":"array","items":{"type":"string","minLength":1},"minItems":3,"maxItems":5}"#,
        prompt: "List 4 programming languages.",
        validate: { text in
            guard let data = text.data(using: .utf8),
                  let arr = try? JSONSerialization.jsonObject(with: data) as? [Any]
            else { return (false, "Not a valid JSON array") }
            guard arr.count >= 3
            else { return (false, "Array has \(arr.count) items, need at least 3") }
            return (true, nil)
        }
    ),
    ConstraintTestCase(
        name: "JSON: Nested objects",
        constraintType: .jsonSchema,
        schema: #"{"type":"object","properties":{"items":{"type":"array","items":{"type":"object","properties":{"name":{"type":"string"},"qty":{"type":"integer"}},"required":["name","qty"]},"minItems":2}},"required":["items"]}"#,
        prompt: "Give me a grocery list with 2 items.",
        validate: { text in
            guard let data = text.data(using: .utf8),
                  let obj = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
                  let items = obj["items"] as? [Any]
            else { return (false, "Not valid JSON with items array") }
            guard items.count >= 2
            else { return (false, "items array has \(items.count) elements, need at least 2") }
            return (true, nil)
        }
    ),
    ConstraintTestCase(
        name: "JSON: Numeric min/max",
        constraintType: .jsonSchema,
        schema: #"{"type":"object","properties":{"temperature":{"type":"integer","minimum":-20,"maximum":50},"unit":{"type":"string","enum":["C","F"]}},"required":["temperature","unit"]}"#,
        prompt: "Temperature for a cold winter day.",
        validate: { text in
            guard let data = text.data(using: .utf8),
                  let obj = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
                  let temp = obj["temperature"] as? Int
            else { return (false, "Not valid JSON with integer temperature") }
            guard temp >= -20, temp <= 50
            else { return (false, "temperature \(temp) out of range [-20, 50]") }
            return (true, nil)
        }
    ),
    ConstraintTestCase(
        name: "Regex: lowercase word",
        constraintType: .regex,
        schema: "[a-z]+",
        prompt: "Say a single lowercase word.",
        validate: { text in
            let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines)
            let range = trimmed.range(of: "^[a-z]+$", options: .regularExpression)
            guard range != nil
            else { return (false, "'\(trimmed)' does not match ^[a-z]+$") }
            return (true, nil)
        }
    ),
    ConstraintTestCase(
        name: "Regex: phone NNN-NNNN",
        constraintType: .regex,
        schema: "[0-9]{3}-[0-9]{4}",
        prompt: "Give me a 7-digit phone number NNN-NNNN.",
        validate: { text in
            let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines)
            let range = trimmed.range(of: #"^[0-9]{3}-[0-9]{4}$"#, options: .regularExpression)
            guard range != nil
            else { return (false, "'\(trimmed)' does not match NNN-NNNN pattern") }
            return (true, nil)
        }
    ),
    ConstraintTestCase(
        name: "Regex: color alternation",
        constraintType: .regex,
        schema: "red|green|blue",
        prompt: "Name a primary light color.",
        validate: { text in
            let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines)
            guard trimmed == "red" || trimmed == "green" || trimmed == "blue"
            else { return (false, "'\(trimmed)' is not exactly 'red', 'green', or 'blue'") }
            return (true, nil)
        }
    ),
    ConstraintTestCase(
        name: #"Regex: color\s number"#,
        constraintType: .regex,
        schema: #"(red|green|blue)\s[0-9]{1,3}"#,
        prompt: "Pick a color from red/green/blue then whitespace then a number 1-999.",
        validate: { text in
            let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines)
            let pattern = #"^(red|green|blue)\s[0-9]{1,3}$"#
            guard let regex = try? NSRegularExpression(pattern: pattern),
                  regex.firstMatch(in: trimmed, range: NSRange(trimmed.startIndex..., in: trimmed)) != nil
            else { return (false, "'\(trimmed)' does not match (red|green|blue)\\s[0-9]{1,3}") }
            return (true, nil)
        }
    ),
    ConstraintTestCase(
        name: "Grammar: Lark greeting",
        constraintType: .grammar,
        schema: "start: greeting NAME \"!\"\ngreeting: \"Hello\" | \"Hi\" | \"Hey\"\nNAME: /[A-Z][a-z]+/",
        prompt: "Greet someone named Alice.",
        validate: { text in
            let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines)
            guard !trimmed.isEmpty
            else { return (false, "Output is empty") }
            guard trimmed.hasSuffix("!")
            else { return (false, "Output '\(trimmed)' does not end with '!'") }
            return (true, nil)
        }
    ),
]

// MARK: - ViewModel

final class StructuredOutputViewModel: ObservableObject, @unchecked Sendable {
    @Published var output: String = ""
    @Published var status: String = ""
    @Published var busy: Bool = false
    @Published var testRunning: Bool = false
    @Published var testOutput: String = ""

    private var modelPath: String {
        let doc = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask).first!
        return doc.appendingPathComponent(kModelRelativePath).path
    }

    func refreshStatus() {
        status = FileManager.default.fileExists(atPath: modelPath)
            ? "Ready — pick a schema and send a prompt."
            : "Model missing at \(modelPath). Run `make download-model`, then `make dev i`."
    }

    func run(prompt: String, schema: String) {
        guard !prompt.isEmpty, !schema.isEmpty else { return }
        guard FileManager.default.fileExists(atPath: modelPath) else { refreshStatus(); return }

        busy = true
        output = ""
        status = "Running constrained decoding…"

        let path = modelPath
        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }
            let lmSettings = AiSettings(
                modelPath: path,
                accelerator: .auto,
                numThreads: 4,
                enableVision: false,
                enableAudio: false,
                visionAccelerator: .gpu,
                audioAccelerator: .cpu,
                allowFallback: true,
                waitTimeoutSeconds: 120,
                maxBatchSize: 1,
                normalizeEmbeddings: true,
                historyOverflowPolicy: .stop
            )
            let connector = LiteRtLm.makeChatCompletion(modelPath: path, settings: lmSettings) as! LiteRtLmChatCompletion

            let constraint = ConstrainedDecoding(type: .jsonSchema, constraint: schema)
            let exec = ExecutionSettings(
                temperature: 0.2,
                maxTokens: 256,
                topP: 0.95,
                stopSequences: [],
                candidateCount: 1,
                tools: [],
                toolChoice: nil,
                constrainedDecoding: constraint
            )

            let part = ContentPart(type: .text, text: prompt)
            let userMsg = ChatMessage(role: .user, parts: [part], toolResults: [], metadata: [:])
            let result = connector.runCompletion(history: [userMsg], settings: exec)

            await MainActor.run {
                self.output = result.text.isEmpty ? "(empty response)" : result.text
                self.busy = false
                self.refreshStatus()
            }
        }
    }

    func runTests() {
        guard FileManager.default.fileExists(atPath: modelPath) else { refreshStatus(); return }

        testRunning = true
        testOutput = ""

        let path = modelPath
        let tests = kConstraintTestCases
        let total = tests.count

        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }

            let lmSettings = AiSettings(
                modelPath: path,
                accelerator: .auto,
                numThreads: 4,
                enableVision: false,
                enableAudio: false,
                visionAccelerator: .gpu,
                audioAccelerator: .cpu,
                allowFallback: true,
                waitTimeoutSeconds: 120,
                maxBatchSize: 1,
                normalizeEmbeddings: true,
                historyOverflowPolicy: .stop
            )
            let connector = LiteRtLm.makeChatCompletion(modelPath: path, settings: lmSettings) as! LiteRtLmChatCompletion

            var passedCount = 0

            for (i, test) in tests.enumerated() {
                await MainActor.run {
                    self.status = "Running \(i + 1)/\(total): \(test.name)…"
                }

                let constraint = ConstrainedDecoding(type: test.constraintType, constraint: test.schema)
                let exec = ExecutionSettings(
                    temperature: 0.2,
                    maxTokens: 256,
                    topP: 0.95,
                    stopSequences: [],
                    candidateCount: 1,
                    tools: [],
                    toolChoice: nil,
                    constrainedDecoding: constraint
                )

                let part = ContentPart(type: .text, text: test.prompt)
                let userMsg = ChatMessage(role: .user, parts: [part], toolResults: [], metadata: [:])
                let result = connector.runCompletion(history: [userMsg], settings: exec)

                let (passed, reason) = test.validate(result.text)
                if passed { passedCount += 1 }

                let preview = String(result.text.prefix(120)).replacingOccurrences(of: "\n", with: " ")
                var line = "[\(passed ? "PASS" : "FAIL")] \(test.name)\n  → \(preview)"
                if !passed, let reason {
                    line += "\n  ✗ \(reason)"
                }
                line += "\n\n"

                await MainActor.run {
                    self.testOutput += line
                }
            }

            await MainActor.run {
                self.status = "Results: \(passedCount)/\(total) passed"
                self.testRunning = false
            }
        }
    }
}
