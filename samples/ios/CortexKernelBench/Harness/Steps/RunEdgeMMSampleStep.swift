@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import Foundation
import QuartzCore

private let kSampleTimeoutNs: UInt64 = 30_000_000_000  // 30 s

private struct InferOut {
    let text: String
    let promptTok: Int
    let completionTok: Int
    let thinkingContent: String?

    init(text: String, promptTok: Int = 0, completionTok: Int = 0, thinkingContent: String? = nil) {
        self.text            = text
        self.promptTok       = promptTok
        self.completionTok   = completionTok
        self.thinkingContent = thinkingContent
    }
}

struct RunEdgeMMSampleStep: FlowStep {
    let name = "connector.run_edgemm_sample"

    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult {
        guard let key    = ctx.data[ContextKeys.engineKey] as? String,
              let engine = EngineHolder.shared.get(key: key) else {
            return fail("No engine loaded — run lifecycle.load_model first")
        }
        let modelPath = ctx.data[ContextKeys.enginePath] as? String ?? ""
        guard let dataset = ctx.data[ContextKeys.edgemmDataset] as? EdgeMMEvalDataset else {
            return fail("No dataset — run dataset.load_edgemmeval first")
        }
        guard var resultsList = ctx.data[ContextKeys.edgemmResults] as? [EdgeMMResult] else {
            return fail("Results list missing — ensure load_edgemmeval ran")
        }

        let exec = ExecutionSettings(
            temperature:         0.0,
            maxTokens:           512,
            topP:                1.0,
            stopSequences:       [],
            candidateCount:      1,
            tools:               [],
            toolChoice:          nil,
            constrainedDecoding: nil
        )

        let modelAttrs = engine.fetchModelInfo().attributes
        let visionAvailable =
            modelAttrs[MetadataKeys.visionAvailable] == MetadataValues.valueTrue
        let audioAvailable =
            modelAttrs[MetadataKeys.audioAvailable] == MetadataValues.valueTrue

        for sample in dataset.entries {
            let t0 = CACurrentMediaTime()
            var output     = ""
            var skipped    = false
            var skipReason: String? = nil
            var inferOut = InferOut(text: "")

            if sample.needsImage && !visionAvailable {
                skipped    = true
                skipReason = "vision_not_supported"
            } else if sample.needsAudio && !audioAvailable {
                skipped    = true
                skipReason = "audio_not_supported"
            }

            if !skipped {
                do {
                    switch sample.modality {
                    case "text":              inferOut = try await runText(sample, engine: engine, exec: exec)
                    case "structured_output": inferOut = try await runStructuredOutput(sample, engine: engine, exec: exec)
                    case "tool_call":         inferOut = await runToolCall(sample, engine: engine)
                    case "multiturn":         inferOut = try await runMultiTurn(sample, engine: engine, exec: exec, modelPath: modelPath)
                    case "combination":       inferOut = try await runMultiTurn(sample, engine: engine, exec: exec, modelPath: modelPath)
                    case "image":
                        inferOut = await runImage(sample, modelPath: modelPath)
                        if inferOut.text.hasPrefix("__SKIP_") { skipped = true; skipReason = String(inferOut.text.dropFirst(7)) }
                    case "audio":
                        inferOut = await runAudio(sample, modelPath: modelPath)
                        if inferOut.text.hasPrefix("__SKIP_") { skipped = true; skipReason = String(inferOut.text.dropFirst(7)) }
                    default:
                        inferOut = try await runText(sample, engine: engine, exec: exec)
                    }
                } catch {
                    inferOut = InferOut(text: "__ERROR__: \(error.localizedDescription)")
                }
                output = inferOut.text
            }

            let durationMs = (CACurrentMediaTime() - t0) * 1_000
            let (score, passed, metric): (Double, Bool, String) =
                skipped ? (0.0, false, "skipped")
                        : EdgeMMEvalScorer.score(sample, output: output)

            resultsList.append(EdgeMMResult(
                sample:           sample,
                output:           output,
                score:            score,
                passed:           passed,
                metric:           metric,
                durationMs:       durationMs,
                skipped:          skipped,
                skipReason:       skipReason,
                promptTokens:     skipped ? 0 : inferOut.promptTok,
                completionTokens: skipped ? 0 : inferOut.completionTok,
                thinkingContent:  skipped ? nil : inferOut.thinkingContent
            ))
        }

        ctx.data[ContextKeys.edgemmResults] = resultsList

        let scored  = resultsList.filter { !$0.skipped }.count
        let correct = resultsList.filter { $0.passed && !$0.skipped }.count
        return StepResult(
            stepName:   "run_edgemm_sample",
            stepType:   name,
            durationMs: 0,
            passed:     true,
            metadata:   ["total": dataset.size, "scored": scored, "passed": correct,
                         "skipped": resultsList.filter { $0.skipped }.count]
        )
    }

    // MARK: - Image / Audio runners

    private func runImage(_ sample: EdgeMMSample, modelPath: String) async -> InferOut {
        guard !modelPath.isEmpty else { return InferOut(text: "__SKIP_no_model_path") }
        guard let fileName = sample.file_name, !fileName.isEmpty else { return InferOut(text: "__SKIP_no_file_name") }
        let filePath = Bundle.main.bundlePath + "/datasets/edgemmeval/" + fileName
        guard FileManager.default.fileExists(atPath: filePath) else {
            return InferOut(text: "__SKIP_image_not_found")
        }
        let engine = EngineHolder.shared.loadForVision(path: modelPath)
        let info   = engine.fetchModelInfo()
        guard info.attributes[MetadataKeys.visionAvailable] == MetadataValues.valueTrue else {
            return InferOut(text: "__SKIP_vision_not_available")
        }
        let prompt = sample.prompt ?? "Describe this image."
        let exec = ExecutionSettings(
            temperature: 0.0, maxTokens: 512, topP: 1.0,
            stopSequences: [], candidateCount: 1, tools: [], toolChoice: nil, constrainedDecoding: nil)
        return await withTaskGroup(of: InferOut?.self) { group in
            group.addTask {
                // Build history inside task — avoids SE-0414 region capture of non-Sendable [ChatMessage]
                let parts: [ContentPart] = [
                    ContentPart(type: .text, text: prompt),
                    MediaContentParts.fromImageFile(filePath)
                ]
                let msg = ChatMessage(role: .user, parts: parts, toolResults: [], metadata: [:])
                let r = engine.runCompletion(history: [msg], settings: exec)
                return InferOut(
                    text:            r.text.trimmingCharacters(in: .whitespacesAndNewlines),
                    promptTok:       Int(r.usage?.promptTokens ?? 0),
                    completionTok:   Int(r.usage?.completionTokens ?? 0),
                    thinkingContent: r.metadata[MetadataKeys.thinking].flatMap { $0.isEmpty ? nil : $0 }
                )
            }
            group.addTask { try? await Task.sleep(nanoseconds: kSampleTimeoutNs); return nil }
            let first = await group.next()!
            group.cancelAll()
            return first ?? InferOut(text: "__TIMEOUT__")
        }
    }

    private func runAudio(_ sample: EdgeMMSample, modelPath: String) async -> InferOut {
        guard !modelPath.isEmpty else { return InferOut(text: "__SKIP_no_model_path") }
        guard let fileName = sample.file_name, !fileName.isEmpty else { return InferOut(text: "__SKIP_no_file_name") }
        let filePath = Bundle.main.bundlePath + "/datasets/edgemmeval/" + fileName
        guard FileManager.default.fileExists(atPath: filePath) else {
            return InferOut(text: "__SKIP_audio_not_found")
        }
        let engine = EngineHolder.shared.loadForAudio(path: modelPath)
        let info   = engine.fetchModelInfo()
        guard info.attributes[MetadataKeys.audioAvailable] == MetadataValues.valueTrue else {
            return InferOut(text: "__SKIP_audio_not_available")
        }
        let exec = ExecutionSettings(
            temperature: 0.0, maxTokens: 512, topP: 1.0,
            stopSequences: [], candidateCount: 1, tools: [], toolChoice: nil, constrainedDecoding: nil)
        return await withTaskGroup(of: InferOut?.self) { group in
            group.addTask {
                let prompt = sample.prompt?.trimmingCharacters(in: .whitespacesAndNewlines) ?? ""
                var parts: [ContentPart] = []
                if !prompt.isEmpty {
                    parts.append(ContentPart(type: .text, text: prompt))
                }
                parts.append(MediaContentParts.fromAudioFile(filePath))
                let msg = ChatMessage(role: .user, parts: parts, toolResults: [], metadata: [:])
                let r = engine.runCompletion(history: [msg], settings: exec)
                return InferOut(
                    text:            r.text.trimmingCharacters(in: .whitespacesAndNewlines),
                    promptTok:       Int(r.usage?.promptTokens ?? 0),
                    completionTok:   Int(r.usage?.completionTokens ?? 0),
                    thinkingContent: r.metadata[MetadataKeys.thinking].flatMap { $0.isEmpty ? nil : $0 }
                )
            }
            group.addTask { try? await Task.sleep(nanoseconds: kSampleTimeoutNs); return nil }
            let first = await group.next()!
            group.cancelAll()
            return first ?? InferOut(text: "__TIMEOUT__")
        }
    }

    // MARK: - Tool call runner

    private func runToolCall(
        _ sample: EdgeMMSample,
        engine: LiteRtLmChatCompletion
    ) async -> InferOut {
        let tools = toolDefinitions(from: sample.tools ?? [])
        let exec  = ExecutionSettings(
            temperature:         0.0,
            maxTokens:           512,
            topP:                1.0,
            stopSequences:       [],
            candidateCount:      1,
            tools:               tools,
            toolChoice:          nil,
            constrainedDecoding: nil
        )

        // Build history: multi-turn uses scripted turns, single-turn uses prompt
        // Validate early so we can return "" without entering the task group
        if sample.turns == nil {
            guard let p = sample.prompt, !p.isEmpty else { return InferOut(text: "") }
        }

        return await withTaskGroup(of: InferOut?.self) { group in
            group.addTask {
                // Build msgs inside task — ChatMessage is non-Sendable (SE-0414)
                let msgs: [ChatMessage]
                if let turns = sample.turns {
                    let evalTurn = sample.eval_turn ?? turns.count
                    var built: [ChatMessage] = []
                    for turn in turns.sorted(by: { $0.turn < $1.turn }) {
                        if turn.turn > evalTurn { break }
                        let content = turn.role == "tool" ? "[Tool result]: \(turn.content ?? "")" : (turn.content ?? "")
                        let role: ChatRole = turn.role == "system"    ? .system
                                           : turn.role == "assistant" ? .assistant
                                           : .user
                        let part = ContentPart(type: .text, text: content)
                        built.append(ChatMessage(role: role, parts: [part], toolResults: [], metadata: [:]))
                    }
                    msgs = built
                } else {
                    let prompt = sample.prompt ?? ""
                    let part = ContentPart(type: .text, text: prompt)
                    msgs = [ChatMessage(role: .user, parts: [part], toolResults: [], metadata: [:])]
                }
                let result = engine.runCompletion(history: msgs, settings: exec)
                let pt = Int(result.usage?.promptTokens ?? 0)
                let ct = Int(result.usage?.completionTokens ?? 0)
                let thinking = result.metadata[MetadataKeys.thinking].flatMap { $0.isEmpty ? nil : $0 }
                guard result.finishReason == .toolCall, !result.toolCalls.isEmpty else {
                    return InferOut(
                        text:            result.text.trimmingCharacters(in: .whitespacesAndNewlines),
                        promptTok:       pt,
                        completionTok:   ct,
                        thinkingContent: thinking
                    )
                }
                var calls: [[String: Any]] = []
                for call in result.toolCalls {
                    let fn: [String: Any] = [JsonKeys.name: call.name, JsonKeys.arguments: call.arguments]
                    calls.append([JsonKeys.function: fn])
                }
                guard let data = try? JSONSerialization.data(withJSONObject: [JsonKeys.toolCalls: calls] as [String: Any]),
                      let json = String(data: data, encoding: .utf8) else {
                    let fallback = result.toolCalls.first.map { "__TOOL__:\($0.name)" } ?? ""
                    return InferOut(text: fallback, promptTok: pt, completionTok: ct, thinkingContent: thinking)
                }
                return InferOut(text: json, promptTok: pt, completionTok: ct, thinkingContent: thinking)
            }
            group.addTask { try? await Task.sleep(nanoseconds: kSampleTimeoutNs); return nil }
            let first = await group.next()!
            group.cancelAll()
            return first ?? InferOut(text: "__TIMEOUT__")
        }
    }

    private func toolDefinitions(from defs: [EdgeMMToolDef]) -> [ToolDefinition] {
        defs.compactMap { d in
            guard let fn = d.function else { return nil }
            let props    = fn.parameters?.properties ?? [:]
            let required = Set(fn.parameters?.required ?? [])
            let params: [ToolParameter] = props.map { (pname, prop) in
                ToolParameter(
                    name:        pname,
                    type:        .string,
                    description: prop.description ?? "",
                    required:    required.contains(pname),
                    enumValues:  prop.enumValues ?? []
                )
            }
            return ToolDefinition(name: fn.name ?? "", description: fn.description ?? "", parameters: params)
        }
    }

    // MARK: - Modality runners

    private func runText(
        _ sample: EdgeMMSample,
        engine: LiteRtLmChatCompletion,
        exec: ExecutionSettings
    ) async throws -> InferOut {
        guard let prompt = sample.prompt, !prompt.isEmpty else { return InferOut(text: "") }
        return await inference(prompt: prompt, engine: engine, exec: exec)
    }

    private func runStructuredOutput(
        _ sample: EdgeMMSample,
        engine: LiteRtLmChatCompletion,
        exec: ExecutionSettings
    ) async throws -> InferOut {
        let prompt     = sample.prompt ?? ""
        let ct         = sample.constraint_type ?? ""
        let constraint = sample.constraint ?? ""

        let hint: String = {
            switch ct {
            case "JSON_SCHEMA":
                return "Respond with valid JSON only matching: \(constraint). No markdown."
            case "REGEX":
                return "Your response must match: \(constraint). Only the matching text."
            case "GRAMMAR":
                return "Use ONLY grammar tokens: \(constraint)."
            default:
                return ""
            }
        }()

        let fullPrompt = hint.isEmpty ? prompt : "\(hint)\n\n\(prompt)"
        return await inference(prompt: fullPrompt, engine: engine, exec: exec)
    }

    // RichTurn — Sendable tuple carrying optional media path for multi-turn samples (SE-0414)
    private typealias RichTurn = (role: String, content: String, mediaPath: String?, mediaType: String?)

    private func runMultiTurn(
        _ sample: EdgeMMSample,
        engine: LiteRtLmChatCompletion,
        exec: ExecutionSettings,
        modelPath: String
    ) async throws -> InferOut {
        guard let turns = sample.turns else {
            return try await runText(sample, engine: engine, exec: exec)
        }
        let evalTurn = sample.eval_turn ?? turns.count

        let multiEngine: LiteRtLmChatCompletion = {
            if sample.needsImage && sample.needsAudio {
                return EngineHolder.shared.loadForVisionAndAudio(path: modelPath)
            } else if sample.needsImage {
                return EngineHolder.shared.loadForVision(path: modelPath)
            } else if sample.needsAudio {
                return EngineHolder.shared.loadForAudio(path: modelPath)
            }
            return engine
        }()

        var history: [RichTurn] = []

        for turn in turns.sorted(by: { $0.turn < $1.turn }) {
            switch turn.role {
            case "system":
                history.append((role: "system", content: turn.content ?? "", mediaPath: nil, mediaType: nil))

            case "user":
                let mediaPath: String? = turn.media.flatMap { m -> String? in
                    guard !m.isEmpty else { return nil }
                    return Bundle.main.bundlePath + "/datasets/edgemmeval/" + m
                }
                history.append((role: "user", content: turn.content ?? "",
                                 mediaPath: mediaPath, mediaType: turn.media_type))
                if turn.turn == evalTurn {
                    return await inferenceWithRichHistory(history: history, engine: multiEngine, exec: exec)
                }

            case "assistant":
                let response: String
                if turn.content == "__PLACEHOLDER__" {
                    // Intermediate inference — only text needed for history injection
                    response = await inferenceWithRichHistory(history: history, engine: multiEngine, exec: exec).text
                } else {
                    response = turn.content ?? ""
                }
                history.append((role: "assistant", content: response, mediaPath: nil, mediaType: nil))

            case "tool":
                history.append((role: "user", content: "[Tool result]: \(turn.content ?? "")",
                                 mediaPath: nil, mediaType: nil))

            default:
                break
            }
        }

        // evalTurn was never reached — run on accumulated history
        return await inferenceWithRichHistory(history: history, engine: multiEngine, exec: exec)
    }

    private func inferenceWithRichHistory(
        history: [RichTurn],
        engine: LiteRtLmChatCompletion,
        exec: ExecutionSettings
    ) async -> InferOut {
        await withTaskGroup(of: InferOut?.self) { group in
            group.addTask {
                let msgs = history.map { entry -> ChatMessage in
                    var parts: [ContentPart] = [
                        ContentPart(type: .text, text: entry.content)
                    ]
                    if let path = entry.mediaPath, let mt = entry.mediaType {
                        switch mt {
                        case "image": parts.append(MediaContentParts.fromImageFile(path))
                        case "audio": parts.append(MediaContentParts.fromAudioFile(path))
                        default: break
                        }
                    }
                    let role: ChatRole = entry.role == "system"    ? .system
                                       : entry.role == "assistant" ? .assistant
                                       : .user
                    return ChatMessage(role: role, parts: parts, toolResults: [], metadata: [:])
                }
                let r = engine.runCompletion(history: msgs, settings: exec)
                return InferOut(
                    text:            r.text.trimmingCharacters(in: .whitespacesAndNewlines),
                    promptTok:       Int(r.usage?.promptTokens ?? 0),
                    completionTok:   Int(r.usage?.completionTokens ?? 0),
                    thinkingContent: r.metadata[MetadataKeys.thinking].flatMap { $0.isEmpty ? nil : $0 }
                )
            }
            group.addTask { try? await Task.sleep(nanoseconds: kSampleTimeoutNs); return nil }
            let first = await group.next()!
            group.cancelAll()
            return first ?? InferOut(text: "__TIMEOUT__")
        }
    }

    // MARK: - Inference helpers

    private func inference(
        prompt: String,
        engine: LiteRtLmChatCompletion,
        exec: ExecutionSettings
    ) async -> InferOut {
        await inferenceWithHistory(history: [(role: "user", content: prompt)], engine: engine, exec: exec)
    }

    // history as Sendable [(role,content)] tuples — ChatMessage rebuilt inside the task (SE-0414)
    private func inferenceWithHistory(
        history: [(role: String, content: String)],
        engine: LiteRtLmChatCompletion,
        exec: ExecutionSettings
    ) async -> InferOut {
        await withTaskGroup(of: InferOut?.self) { group in
            group.addTask {
                let msgs = history.map { entry -> ChatMessage in
                    let part = ContentPart(type: .text, text: entry.content)
                    let role: ChatRole = entry.role == "system"    ? .system
                                       : entry.role == "assistant" ? .assistant
                                       : .user
                    return ChatMessage(role: role, parts: [part], toolResults: [], metadata: [:])
                }
                let r = engine.runCompletion(history: msgs, settings: exec)
                return InferOut(
                    text:            r.text.trimmingCharacters(in: .whitespacesAndNewlines),
                    promptTok:       Int(r.usage?.promptTokens ?? 0),
                    completionTok:   Int(r.usage?.completionTokens ?? 0),
                    thinkingContent: r.metadata[MetadataKeys.thinking].flatMap { $0.isEmpty ? nil : $0 }
                )
            }
            group.addTask {
                try? await Task.sleep(nanoseconds: kSampleTimeoutNs)
                return nil
            }
            let first = await group.next()!
            group.cancelAll()
            return first ?? InferOut(text: "__TIMEOUT__")
        }
    }

    private func fail(_ msg: String) -> StepResult {
        StepResult(stepName: "run_edgemm_sample", stepType: name,
                   durationMs: 0, passed: false, error: msg)
    }
}
