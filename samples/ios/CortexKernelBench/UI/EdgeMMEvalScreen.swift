// EdgeMMEvalScreen.swift — manual test UI for the EdgeMMEval benchmark.

@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import Foundation
import QuartzCore
import SwiftUI

// MARK: - ViewModel

private let kSampleTimeout: UInt64 = 30_000_000_000  // 30 s
private typealias ScreenInferOut = (text: String, promptTok: Int, completionTok: Int)

final class EdgeMMEvalViewModel: ObservableObject, @unchecked Sendable {
    @Published var isBusy:          Bool                              = false
    @Published var progress:        Int                               = 0
    @Published var total:           Int                               = 0
    @Published var status:          String                            = "Press Run to start."
    @Published var errorMessage:    String?                           = nil
    @Published var results:         [EdgeMMResult]                    = []
    @Published var modalityStats:   [String: EdgeMMModalityStats]     = [:]
    @Published var selectedModality: String                           = "all (200)"

    private let modalityOrder = [
        "text", "structured_output", "tool_call",
        "image", "audio", "multiturn", "combination"
    ]

    var orderedStats: [(String, EdgeMMModalityStats)] {
        modalityOrder.compactMap { mod in
            modalityStats[mod].map { (mod, $0) }
        }
    }

    func run(config: ResolvedConfig) {
        guard !isBusy else { return }
        Task { @MainActor in
            self.isBusy        = true
            self.errorMessage  = nil
            self.results       = []
            self.modalityStats = [:]
            self.progress      = 0
            self.status        = "Loading dataset…"
        }

        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }

            // Load dataset
            guard let url = Bundle.main.url(
                forResource:   "metadata",
                withExtension: "jsonl",
                subdirectory:  "datasets/edgemmeval"
            ) else {
                await MainActor.run {
                    self.errorMessage = "Dataset not found. Run scripts/download_edgemmeval.py and rebuild."
                    self.isBusy       = false
                }
                return
            }

            let content: String
            do {
                content = try String(contentsOf: url, encoding: .utf8)
            } catch {
                await MainActor.run {
                    self.errorMessage = "Failed to read dataset: \(error.localizedDescription)"
                    self.isBusy       = false
                }
                return
            }

            let decoder = JSONDecoder()
            let allEntries: [EdgeMMSample] = content
                .components(separatedBy: "\n")
                .filter { !$0.isEmpty }
                .compactMap { try? decoder.decode(EdgeMMSample.self, from: Data($0.utf8)) }

            let modFilter: [String] = await MainActor.run {
                let sel = self.selectedModality.components(separatedBy: " (").first ?? "all"
                return sel == "all" ? [] : [sel.replacingOccurrences(of: " ", with: "_")]
            }

            let entries = modFilter.isEmpty ? allEntries
                : allEntries.filter { modFilter.contains($0.modality) }

            await MainActor.run {
                self.total  = entries.count
                self.status = "Loaded \(entries.count) samples. Loading model…"
            }

            // Load engine
            let rel  = config.model == "default" ? "litertlm/gemma-4-E2B-it.litertlm" : config.model
            let path = ModelPathResolver.resolve(rel)
            let engine: LiteRtLmChatCompletion = EngineHolder.shared.load(path: path, backend: config.backend)

            let exec = ExecutionSettings(
                temperature: 0.0, maxTokens: 512, topP: 1.0,
                stopSequences: [], candidateCount: 1, tools: [],
                toolChoice: nil, constrainedDecoding: nil
            )

            let modelAttrs = engine.fetchModelInfo().attributes
            let visionAvailable =
                modelAttrs[MetadataKeys.visionAvailable] == MetadataValues.valueTrue
            let audioAvailable =
                modelAttrs[MetadataKeys.audioAvailable] == MetadataValues.valueTrue

            let startMs = CACurrentMediaTime() * 1000
            var allResults: [EdgeMMResult] = []

            for (idx, sample) in entries.enumerated() {
                await MainActor.run {
                    self.status = "[\(idx + 1)/\(entries.count)] \(sample.test_id) · \(sample.modality)"
                }

                let t0 = CACurrentMediaTime()
                var output     = ""
                var skipped    = false
                var skipReason: String? = nil

                if sample.needsImage && !visionAvailable {
                    skipped    = true
                    skipReason = "vision_not_supported"
                } else if sample.needsAudio && !audioAvailable {
                    skipped    = true
                    skipReason = "audio_not_supported"
                }

                var inferOut: ScreenInferOut = (text: "", promptTok: 0, completionTok: 0)
                if !skipped {
                    inferOut = await self.infer(sample: sample, engine: engine, exec: exec, modelPath: path)
                    output = inferOut.text
                    if output.hasPrefix("__SKIP_") {
                        skipped    = true
                        skipReason = String(output.dropFirst(7))
                        output     = ""
                    }
                }

                let durationMs = (CACurrentMediaTime() - t0) * 1_000
                let (score, passed, metric): (Double, Bool, String) =
                    skipped ? (0.0, false, "skipped")
                            : EdgeMMEvalScorer.score(sample, output: output)

                let result = EdgeMMResult(
                    sample:           sample,
                    output:           output,
                    score:            score,
                    passed:           passed,
                    metric:           metric,
                    durationMs:       durationMs,
                    skipped:          skipped,
                    skipReason:       skipReason,
                    promptTokens:     skipped ? 0 : inferOut.promptTok,
                    completionTokens: skipped ? 0 : inferOut.completionTok
                )
                allResults.append(result)

                let stats = self.computeStats(allResults)
                await MainActor.run {
                    self.results       = allResults
                    self.progress      = idx + 1
                    self.modalityStats = stats
                }
            }

            let scored  = allResults.filter { !$0.skipped }.count
            let correct = allResults.filter { $0.passed && !$0.skipped }.count
            let pct     = scored > 0 ? correct * 100 / scored : 0

            let stopMs = CACurrentMediaTime() * 1000
            try? CtrfExporter.write(allResults, config: config, startMs: startMs, stopMs: stopMs,
                                    timestamped: AppSettings.shared.timestampedReports)

            await MainActor.run {
                self.status = "Done · \(pct)% pass rate (\(correct)/\(scored))"
                self.isBusy = false
            }
        }
    }

    // MARK: - Inference helpers

    private func infer(
        sample: EdgeMMSample,
        engine: LiteRtLmChatCompletion,
        exec: ExecutionSettings,
        modelPath: String
    ) async -> ScreenInferOut {
        do {
            switch sample.modality {
            case "text":              return try await inferText(sample, engine: engine, exec: exec)
            case "structured_output": return try await inferStructured(sample, engine: engine, exec: exec)
            case "tool_call":         return await inferToolCall(sample, engine: engine)
            case "multiturn":         return try await inferMultiTurn(sample, engine: engine, exec: exec, modelPath: modelPath)
            case "combination":       return try await inferMultiTurn(sample, engine: engine, exec: exec, modelPath: modelPath)
            case "image":             return await inferImage(sample, modelPath: modelPath, exec: exec)
            case "audio":             return await inferAudio(sample, modelPath: modelPath, exec: exec)
            default:                  return try await inferText(sample, engine: engine, exec: exec)
            }
        } catch {
            return (text: "__ERROR__: \(error.localizedDescription)", promptTok: 0, completionTok: 0)
        }
    }

    private func inferImage(
        _ sample: EdgeMMSample,
        modelPath: String,
        exec: ExecutionSettings
    ) async -> ScreenInferOut {
        guard !modelPath.isEmpty else { return (text: "__SKIP_no_model_path", promptTok: 0, completionTok: 0) }
        guard let fileName = sample.file_name, !fileName.isEmpty else { return (text: "__SKIP_no_file_name", promptTok: 0, completionTok: 0) }
        let filePath = Bundle.main.bundlePath + "/datasets/edgemmeval/" + fileName
        guard FileManager.default.fileExists(atPath: filePath) else { return (text: "__SKIP_image_not_found", promptTok: 0, completionTok: 0) }
        let engine = EngineHolder.shared.loadForVision(path: modelPath)
        let info   = engine.fetchModelInfo()
        guard info.attributes[MetadataKeys.visionAvailable] == MetadataValues.valueTrue else { return (text: "__SKIP_vision_not_available", promptTok: 0, completionTok: 0) }
        let prompt = sample.prompt ?? "Describe this image."
        return await withTaskGroup(of: ScreenInferOut?.self) { group in
            group.addTask {
                // Build history inside task — avoids SE-0414 region capture of non-Sendable [ChatMessage]
                let parts: [ContentPart] = [
                    ContentPart(type: .text, text: prompt),
                    MediaContentParts.fromImageFile(filePath)
                ]
                let msg = ChatMessage(role: .user, parts: parts, toolResults: [], metadata: [:])
                let r = engine.runCompletion(history: [msg], settings: exec)
                return (text: r.text.trimmingCharacters(in: .whitespacesAndNewlines),
                        promptTok: Int(r.usage?.promptTokens ?? 0),
                        completionTok: Int(r.usage?.completionTokens ?? 0))
            }
            group.addTask { try? await Task.sleep(nanoseconds: kSampleTimeout); return nil }
            let first = await group.next()!
            group.cancelAll()
            return first ?? (text: "__TIMEOUT__", promptTok: 0, completionTok: 0)
        }
    }

    private func inferText(
        _ sample: EdgeMMSample,
        engine: LiteRtLmChatCompletion,
        exec: ExecutionSettings
    ) async throws -> ScreenInferOut {
        guard let prompt = sample.prompt, !prompt.isEmpty else { return (text: "", promptTok: 0, completionTok: 0) }
        return await inferPrompt(prompt, engine: engine, exec: exec)
    }

    private func inferStructured(
        _ sample: EdgeMMSample,
        engine: LiteRtLmChatCompletion,
        exec: ExecutionSettings
    ) async throws -> ScreenInferOut {
        let prompt     = sample.prompt ?? ""
        let ct         = sample.constraint_type ?? ""
        let constraint = sample.constraint ?? ""
        let hint: String = {
            switch ct {
            case "JSON_SCHEMA": return "Respond with valid JSON only matching: \(constraint). No markdown."
            case "REGEX":       return "Your response must match: \(constraint). Only the matching text."
            case "GRAMMAR":     return "Use ONLY grammar tokens: \(constraint)."
            default:            return ""
            }
        }()
        let full = hint.isEmpty ? prompt : "\(hint)\n\n\(prompt)"
        return await inferPrompt(full, engine: engine, exec: exec)
    }

    private func inferAudio(
        _ sample: EdgeMMSample,
        modelPath: String,
        exec: ExecutionSettings
    ) async -> ScreenInferOut {
        guard !modelPath.isEmpty else { return (text: "__SKIP_no_model_path", promptTok: 0, completionTok: 0) }
        guard let fileName = sample.file_name, !fileName.isEmpty else { return (text: "__SKIP_no_file_name", promptTok: 0, completionTok: 0) }
        let filePath = Bundle.main.bundlePath + "/datasets/edgemmeval/" + fileName
        guard FileManager.default.fileExists(atPath: filePath) else { return (text: "__SKIP_audio_not_found", promptTok: 0, completionTok: 0) }
        let engine = EngineHolder.shared.loadForAudio(path: modelPath)
        let info   = engine.fetchModelInfo()
        guard info.attributes[MetadataKeys.audioAvailable] == MetadataValues.valueTrue else { return (text: "__SKIP_audio_not_available", promptTok: 0, completionTok: 0) }
        return await withTaskGroup(of: ScreenInferOut?.self) { group in
            group.addTask {
                // Build inside task — avoids SE-0414 region capture of non-Sendable [ChatMessage]
                let prompt = sample.prompt?.trimmingCharacters(in: .whitespacesAndNewlines) ?? ""
                var parts: [ContentPart] = []
                if !prompt.isEmpty {
                    parts.append(ContentPart(type: .text, text: prompt))
                }
                parts.append(MediaContentParts.fromAudioFile(filePath))
                let msg = ChatMessage(role: .user, parts: parts, toolResults: [], metadata: [:])
                let r = engine.runCompletion(history: [msg], settings: exec)
                return (text: r.text.trimmingCharacters(in: .whitespacesAndNewlines),
                        promptTok: Int(r.usage?.promptTokens ?? 0),
                        completionTok: Int(r.usage?.completionTokens ?? 0))
            }
            group.addTask { try? await Task.sleep(nanoseconds: kSampleTimeout); return nil }
            let first = await group.next()!
            group.cancelAll()
            return first ?? (text: "__TIMEOUT__", promptTok: 0, completionTok: 0)
        }
    }

    private func inferToolCall(
        _ sample: EdgeMMSample,
        engine: LiteRtLmChatCompletion
    ) async -> ScreenInferOut {
        let tools = toolDefinitions(from: sample.tools ?? [])
        let exec  = ExecutionSettings(
            temperature: 0.0, maxTokens: 512, topP: 1.0,
            stopSequences: [], candidateCount: 1,
            tools: tools, toolChoice: nil, constrainedDecoding: nil
        )

        // Validate early so we can return "" without entering the task group
        if sample.turns == nil {
            guard let p = sample.prompt, !p.isEmpty else { return (text: "", promptTok: 0, completionTok: 0) }
        }

        return await withTaskGroup(of: ScreenInferOut?.self) { group in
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
                guard result.finishReason == .toolCall, !result.toolCalls.isEmpty else {
                    return (text: result.text.trimmingCharacters(in: .whitespacesAndNewlines), promptTok: pt, completionTok: ct)
                }
                var calls: [[String: Any]] = []
                for call in result.toolCalls {
                    let fn: [String: Any] = [JsonKeys.name: call.name, JsonKeys.arguments: call.arguments]
                    calls.append([JsonKeys.function: fn])
                }
                guard let data = try? JSONSerialization.data(withJSONObject: [JsonKeys.toolCalls: calls] as [String: Any]),
                      let json = String(data: data, encoding: .utf8) else {
                    let fallback = result.toolCalls.first.map { "__TOOL__:\($0.name)" } ?? ""
                    return (text: fallback, promptTok: pt, completionTok: ct)
                }
                return (text: json, promptTok: pt, completionTok: ct)
            }
            group.addTask { try? await Task.sleep(nanoseconds: kSampleTimeout); return nil }
            let first = await group.next()!
            group.cancelAll()
            return first ?? (text: "__TIMEOUT__", promptTok: 0, completionTok: 0)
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

    private func inferMultiTurn(
        _ sample: EdgeMMSample,
        engine: LiteRtLmChatCompletion,
        exec: ExecutionSettings,
        modelPath: String
    ) async throws -> ScreenInferOut {
        guard let turns = sample.turns else { return try await inferText(sample, engine: engine, exec: exec) }
        let evalTurn = sample.eval_turn ?? turns.count

        let multiEngine: LiteRtLmChatCompletion
        if sample.needsImage && sample.needsAudio {
            multiEngine = EngineHolder.shared.loadForVisionAndAudio(path: modelPath)
        } else if sample.needsImage {
            multiEngine = EngineHolder.shared.loadForVision(path: modelPath)
        } else if sample.needsAudio {
            multiEngine = EngineHolder.shared.loadForAudio(path: modelPath)
        } else {
            multiEngine = engine
        }

        // RichTurn is Sendable — ChatMessage built inside the task (SE-0414)
        typealias RichTurn = (role: String, content: String, mediaPath: String?, mediaType: String?)
        var history: [RichTurn] = []

        for turn in turns.sorted(by: { $0.turn < $1.turn }) {
            switch turn.role {
            case "system":
                history.append((role: "system", content: turn.content ?? "", mediaPath: nil, mediaType: nil))
            case "user":
                let mediaPath = turn.media.map { Bundle.main.bundlePath + "/datasets/edgemmeval/" + $0 }
                history.append((role: "user", content: turn.content ?? "", mediaPath: mediaPath, mediaType: turn.media_type))
                if turn.turn == evalTurn {
                    return await inferRichHistory(history, engine: multiEngine, exec: exec)
                }
            case "assistant":
                if turn.content == "__PLACEHOLDER__" {
                    // Intermediate inference — only text needed for history injection
                    let text = await inferRichHistory(history, engine: multiEngine, exec: exec).text
                    history.append((role: "assistant", content: text, mediaPath: nil, mediaType: nil))
                } else {
                    history.append((role: "assistant", content: turn.content ?? "", mediaPath: nil, mediaType: nil))
                }
            case "tool":
                history.append((role: "user", content: "[Tool result]: \(turn.content ?? "")", mediaPath: nil, mediaType: nil))
            default: break
            }
        }
        return await inferRichHistory(history, engine: multiEngine, exec: exec)
    }

    // Builds ChatMessage list with optional media inside the task to satisfy SE-0414
    private func inferRichHistory(
        _ history: [(role: String, content: String, mediaPath: String?, mediaType: String?)],
        engine: LiteRtLmChatCompletion,
        exec: ExecutionSettings
    ) async -> ScreenInferOut {
        await withTaskGroup(of: ScreenInferOut?.self) { group in
            group.addTask {
                let msgs = history.map { entry -> ChatMessage in
                    var parts: [ContentPart] = [ContentPart(type: .text, text: entry.content)]
                    if let mp = entry.mediaPath, FileManager.default.fileExists(atPath: mp) {
                        switch entry.mediaType {
                        case "image": parts.append(MediaContentParts.fromImageFile(mp))
                        case "audio": parts.append(MediaContentParts.fromAudioFile(mp))
                        default: break
                        }
                    }
                    let role: ChatRole = entry.role == "system"    ? .system
                                       : entry.role == "assistant" ? .assistant
                                       : .user
                    return ChatMessage(role: role, parts: parts, toolResults: [], metadata: [:])
                }
                let r = engine.runCompletion(history: msgs, settings: exec)
                return (text: r.text.trimmingCharacters(in: .whitespacesAndNewlines),
                        promptTok: Int(r.usage?.promptTokens ?? 0),
                        completionTok: Int(r.usage?.completionTokens ?? 0))
            }
            group.addTask { try? await Task.sleep(nanoseconds: kSampleTimeout); return nil }
            let first = await group.next()!
            group.cancelAll()
            return first ?? (text: "__TIMEOUT__", promptTok: 0, completionTok: 0)
        }
    }

    private func inferPrompt(
        _ prompt: String,
        engine: LiteRtLmChatCompletion,
        exec: ExecutionSettings
    ) async -> ScreenInferOut {
        await withTaskGroup(of: ScreenInferOut?.self) { group in
            group.addTask {
                // Build history inside task — avoids SE-0414 region capture of non-Sendable [ChatMessage]
                let part = ContentPart(type: .text, text: prompt)
                let hist = [ChatMessage(role: .user, parts: [part], toolResults: [], metadata: [:])]
                let r = engine.runCompletion(history: hist, settings: exec)
                return (text: r.text.trimmingCharacters(in: .whitespacesAndNewlines),
                        promptTok: Int(r.usage?.promptTokens ?? 0),
                        completionTok: Int(r.usage?.completionTokens ?? 0))
            }
            group.addTask {
                try? await Task.sleep(nanoseconds: kSampleTimeout)
                return nil
            }
            let first = await group.next()!
            group.cancelAll()
            return first ?? (text: "__TIMEOUT__", promptTok: 0, completionTok: 0)
        }
    }

    private func computeStats(_ results: [EdgeMMResult]) -> [String: EdgeMMModalityStats] {
        Dictionary(grouping: results, by: { $0.sample.modality }).mapValues { rs in
            buildModalityStats(rs)
        }
    }

    private func buildModalityStats(_ rs: [EdgeMMResult]) -> EdgeMMModalityStats {
        let scored   = rs.filter { !$0.skipped }
        let passed   = scored.filter { $0.passed }.count
        let avgScore = scored.isEmpty ? 0.0 : scored.map(\.score).reduce(0, +) / Double(scored.count)
        let errors   = scored.filter { $0.failureMode == "error" }.count
        let timeouts = scored.filter { $0.failureMode == "timeout" }.count

        let latencies = scored.map(\.durationMs).sorted()
        let avgLatency = latencies.isEmpty ? 0.0 : latencies.reduce(0, +) / Double(latencies.count)

        let genuine = scored.filter { $0.failureMode == nil }
        let ratios: [Double] = genuine.compactMap { r in
            guard let ref = r.sample.reference, ref.count > 0 else { return nil }
            return Double(r.output.count) / Double(ref.count)
        }

        let scores   = scored.map(\.score)
        let variance = scores.count > 1
            ? scores.map { ($0 - avgScore) * ($0 - avgScore) }.reduce(0, +) / Double(scores.count)
            : 0.0
        let stdDev = sqrt(variance)
        let sortedS = scores.sorted()
        let median: Double = {
            guard !sortedS.isEmpty else { return 0.0 }
            let mid = sortedS.count / 2
            return sortedS.count % 2 == 0 ? (sortedS[mid - 1] + sortedS[mid]) / 2.0 : sortedS[mid]
        }()
        let nearMiss = scored.filter { !$0.passed && $0.score >= 0.5 }.count

        let withTokens = scored.filter { $0.completionTokens > 0 }
        let avgTps  = withTokens.isEmpty ? 0.0 : withTokens.map(\.tokensPerSec).reduce(0, +) / Double(withTokens.count)
        let avgCtok = withTokens.isEmpty ? 0.0 : withTokens.map { Double($0.completionTokens) }.reduce(0, +) / Double(withTokens.count)
        let avgPtok = withTokens.isEmpty ? 0.0 : withTokens.map { Double($0.promptTokens) }.reduce(0, +) / Double(withTokens.count)

        return EdgeMMModalityStats(
            modality:            rs[0].sample.modality,
            total:               rs.count,
            passed:              passed,
            skipped:             rs.filter { $0.skipped }.count,
            avgScore:            avgScore,
            avgLatencyMs:        avgLatency,
            p50LatencyMs:        percentile(latencies, 50),
            p95LatencyMs:        percentile(latencies, 95),
            errorCount:          errors,
            timeoutCount:        timeouts,
            avgLengthRatio:      ratios.isEmpty ? 0.0 : ratios.reduce(0, +) / Double(ratios.count),
            scoreStdDev:         stdDev,
            medianScore:         median,
            nearMissCount:       nearMiss,
            avgTokensPerSec:     avgTps,
            avgCompletionTokens: avgCtok,
            avgPromptTokens:     avgPtok
        )
    }

    private func percentile(_ sorted: [Double], _ p: Int) -> Double {
        guard !sorted.isEmpty else { return 0.0 }
        let idx = min(Int(Double(p) / 100.0 * Double(sorted.count - 1)), sorted.count - 1)
        return sorted[idx]
    }
}

// MARK: - View

struct EdgeMMEvalScreen: View {
    let config: ResolvedConfig
    @StateObject private var vm = EdgeMMEvalViewModel()

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                Text("EdgeMMEval").font(.headline)
                Text("\(config.model) · \(config.backend.uppercased())").font(.caption).foregroundStyle(.secondary)

                Divider()

                // Modality picker
                if !vm.isBusy {
                    Text("Modality").font(.caption).fontWeight(.medium)
                    LazyVGrid(columns: Array(repeating: GridItem(.flexible()), count: 4), spacing: 6) {
                        ForEach([
                            "all (200)", "text (39)", "structured_output (30)", "tool_call (12)",
                            "image (34)", "audio (33)", "multiturn (24)", "combination (28)"
                        ], id: \.self) { choice in
                            let active = vm.selectedModality == choice
                            Button {
                                vm.selectedModality = choice
                            } label: {
                                Text((choice.components(separatedBy: " (").first ?? choice)
                                        .replacingOccurrences(of: "_", with: " "))
                                    .font(.caption2)
                                    .lineLimit(1)
                                    .minimumScaleFactor(0.6)
                                    .padding(.vertical, 6)
                                    .frame(maxWidth: .infinity)
                                    .background(active ? Color.accentColor.opacity(0.15) : Color.secondary.opacity(0.08))
                                    .overlay(
                                        RoundedRectangle(cornerRadius: 6)
                                            .stroke(active ? Color.accentColor : Color.secondary.opacity(0.3), lineWidth: 1)
                                    )
                                    .cornerRadius(6)
                                    .foregroundStyle(active ? Color.accentColor : .primary)
                            }
                            .buttonStyle(.plain)
                        }
                    }
                }

                Divider()

                // Progress
                if vm.total > 0 {
                    ProgressView(value: Double(vm.progress), total: Double(vm.total))
                    HStack {
                        Text("\(vm.progress) / \(vm.total)").font(.caption)
                        Spacer()
                        let scored  = vm.results.filter { !$0.skipped }.count
                        let correct = vm.results.filter { $0.passed && !$0.skipped }.count
                        let pct     = scored > 0 ? correct * 100 / scored : 0
                        Text("\(pct)% overall")
                            .font(.caption)
                            .foregroundStyle(passRateColor(pct))
                    }
                }

                // Per-modality bars
                if !vm.orderedStats.isEmpty {
                    Text("By modality").font(.caption).fontWeight(.medium)
                    ForEach(vm.orderedStats, id: \.0) { mod, stats in
                        ModalityBarRow(modality: mod, stats: stats)
                    }
                }

                // Status
                Text(vm.status).font(.caption).foregroundStyle(.secondary)
                if let err = vm.errorMessage {
                    Text(err).font(.caption).foregroundStyle(.red)
                }

                // Skipped
                let skipped = vm.results.filter { $0.skipped }
                if !skipped.isEmpty {
                    let vision = skipped.filter { $0.skipReason == "vision_not_supported" }.count
                    let audio  = skipped.filter { $0.skipReason == "audio_not_supported" }.count
                    Text("\(skipped.count) skipped — \(vision) vision, \(audio) audio")
                        .font(.caption).foregroundStyle(.secondary)
                }

                Divider()

                Button {
                    vm.run(config: config)
                } label: {
                    HStack {
                        if vm.isBusy {
                            ProgressView().scaleEffect(0.8)
                            Text("Running \(vm.progress) / \(vm.total)…")
                        } else {
                            Text("Run \(vm.selectedModality)")
                        }
                    }
                    .frame(maxWidth: .infinity)
                }
                .buttonStyle(.borderedProminent)
                .disabled(vm.isBusy)

                // Failed
                let failed = vm.results.filter { !$0.passed && !$0.skipped }
                if !failed.isEmpty {
                    Divider()
                    Text("Failed (\(failed.count))").font(.caption).fontWeight(.medium)
                    ForEach(Array(failed.enumerated()), id: \.offset) { _, result in
                        FailedResultRow(result: result)
                    }
                }
            }
            .padding()
        }
        .navigationTitle("EdgeMMEval")
    }
}

// MARK: - Sub-views

private struct ModalityBarRow: View {
    let modality: String
    let stats:    EdgeMMModalityStats

    var body: some View {
        let pct    = Int(stats.passRate * 100)
        let filled = min(pct / 5, 20)
        let color  = passRateColor(pct)
        let scored = stats.total - stats.skipped

        VStack(alignment: .leading, spacing: 1) {
            HStack(spacing: 8) {
                Text(modality.replacingOccurrences(of: "_", with: " "))
                    .font(.caption2)
                    .frame(width: 100, alignment: .leading)
                    .lineLimit(1)

                Text(String(repeating: "█", count: filled) + String(repeating: "░", count: 20 - filled))
                    .font(.system(.caption2, design: .monospaced))
                    .foregroundStyle(color)
                    .frame(maxWidth: .infinity, alignment: .leading)

                Text("\(pct)%")
                    .font(.system(.caption2, design: .monospaced))
                    .foregroundStyle(color)
                    .frame(width: 32, alignment: .trailing)

                Text("(\(stats.passed)/\(scored)\(stats.skipped > 0 ? "+\(stats.skipped)s" : ""))")
                    .font(.caption2)
                    .foregroundStyle(.secondary)
                    .frame(width: 64, alignment: .trailing)
            }

            if stats.avgLatencyMs > 0 {
                // Quality line: score distribution
                HStack(spacing: 8) {
                    Text(String(format: "med %.2f  σ %.2f", stats.medianScore, stats.scoreStdDev))
                        .font(.system(.caption2, design: .monospaced))
                        .foregroundStyle(.secondary)
                    if stats.nearMissCount > 0 {
                        Text("near-miss \(stats.nearMissCount)")
                            .font(.caption2)
                            .foregroundStyle(Color(red: 0.73, green: 0.46, blue: 0.09))
                    }
                    if stats.avgLengthRatio > 0 {
                        Text(String(format: "×%.1f", stats.avgLengthRatio))
                            .font(.system(.caption2, design: .monospaced))
                            .foregroundStyle(.secondary)
                    }
                    if stats.avgTokensPerSec > 0 {
                        Text(String(format: "%.1f tok/s", stats.avgTokensPerSec))
                            .font(.system(.caption2, design: .monospaced))
                            .foregroundStyle(.secondary)
                    }
                }
                .padding(.leading, 108)
                // Latency + infra health line
                HStack(spacing: 8) {
                    Text(String(format: "avg %.1fs  P95 %.1fs",
                                stats.avgLatencyMs / 1000, stats.p95LatencyMs / 1000))
                        .font(.system(.caption2, design: .monospaced))
                        .foregroundStyle(.secondary)
                    if stats.errorCount > 0 {
                        Text("err \(stats.errorCount)")
                            .font(.caption2)
                            .foregroundStyle(.red)
                    }
                    if stats.timeoutCount > 0 {
                        Text("to \(stats.timeoutCount)")
                            .font(.caption2)
                            .foregroundStyle(Color(red: 0.73, green: 0.46, blue: 0.09))
                    }
                }
                .padding(.leading, 108)
            }
        }
    }
}

private struct FailedResultRow: View {
    let result: EdgeMMResult

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            HStack {
                Text("\(result.sample.test_id) [\(result.sample.modality)]")
                    .font(.system(.caption2, design: .monospaced))
                    .foregroundStyle(.secondary)
                Spacer()
                Text(String(format: "%.2f", result.score))
                    .font(.system(.caption2, design: .monospaced))
                    .foregroundStyle(.red)
            }
            Text("expected: \(String((result.sample.reference ?? "").prefix(60)))")
                .font(.caption2)
                .foregroundStyle(.green)
            Text("got:      \(String(result.output.prefix(60)))")
                .font(.caption2)
                .foregroundStyle(.red)
        }
        .padding(.vertical, 2)
    }
}

private func passRateColor(_ pct: Int) -> Color {
    pct >= 80 ? Color(red: 0.39, green: 0.60, blue: 0.13)
              : pct >= 60 ? Color(red: 0.73, green: 0.46, blue: 0.09)
                          : Color(red: 0.89, green: 0.29, blue: 0.29)
}
