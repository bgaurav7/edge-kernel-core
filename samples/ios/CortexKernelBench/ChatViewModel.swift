//
//  ChatViewModel.swift
//  CortexKernelDemo
//
//  ViewModel for the merged Chat + Tool-calling + Audio screen.
//  Threading: runCompletion is blocking — called on a background Task so the
//  MainActor is never blocked. All UI mutations are @MainActor.
//

@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import AVFoundation
import Foundation
import UIKit

private let kModelRelativePath = "litertlm/gemma-4-E2B-it.litertlm"

// MARK: - Display line

struct ChatLine: Identifiable {
    let id = UUID()
    let tag: String    // "user" | "assistant" | "tool_call" | "tool_result" | "error"
    let text: String
    var metrics: String = ""
    var image: UIImage? = nil
}

typealias ToolLine = ChatLine

/// Thread-safe flag set when the user taps Stop (read from streaming callbacks).
private final class UserCancelFlag: @unchecked Sendable {
    private let lock = NSLock()
    private var value = false
    func set(_ v: Bool) { lock.lock(); value = v; lock.unlock() }
    func get() -> Bool { lock.lock(); defer { lock.unlock() }; return value }
}

/// Bumped on each send and on stop — stale inference tasks must not commit a full reply.
private final class InferenceEpoch: @unchecked Sendable {
    private let lock = NSLock()
    private var value = 0
    @discardableResult
    func increment() -> Int {
        lock.lock()
        value += 1
        let v = value
        lock.unlock()
        return v
    }
    func get() -> Int { lock.lock(); defer { lock.unlock() }; return value }
}

// MARK: - StreamCollector

private final class StreamCollector: StreamingCallback {
    private let chunkFn: (StreamingChunk) -> Void
    private let completeFn: (TokenUsage?) -> Void
    private let errorFn: (String) -> Void
    init(chunk: @escaping (StreamingChunk) -> Void,
         complete: @escaping (TokenUsage?) -> Void,
         error: @escaping (String) -> Void) {
        chunkFn = chunk; completeFn = complete; errorFn = error
    }
    func onChunk(chunk: StreamingChunk) { chunkFn(chunk) }
    func onComplete(usage: TokenUsage?) { completeFn(usage) }
    func onError(message: String) { errorFn(message) }
}

// MARK: - ViewModel

final class ChatViewModel: ObservableObject, @unchecked Sendable {
    @Published var lines: [ChatLine] = []
    @Published var status: String = ""
    @Published var busy: Bool = false
    @Published var toolsEnabled: Bool = true
    @Published var thinkingEnabled: Bool = false
    @Published var isRecording: Bool = false
    @Published var streamingText: String? = nil
    @Published var truncationNotice: String? = nil

    private var chatHistory: [ChatMessage] = []
    private var cachedConnector: LiteRtLmChatCompletion?
    private var streamListener: (any StreamingCallback)?
    private let userCancelled = UserCancelFlag()
    private let inferenceEpoch = InferenceEpoch()

    private var modelPath: String {
        let doc = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask).first!
        return doc.appendingPathComponent(kModelRelativePath).path
    }

    private let weatherTool: ToolDefinition = {
        let locationParam = ToolParameter(
            name: "location",
            type: .string,
            description: "City or place name, e.g. London",
            required: true,
            enumValues: []
        )
        let unitParam = ToolParameter(
            name: "unit",
            type: .string,
            description: "Temperature unit",
            required: false,
            enumValues: ["celsius", "fahrenheit"]
        )
        return ToolDefinition(
            name: "get_weather",
            description: "Get current weather conditions for a city or location.",
            parameters: [locationParam, unitParam]
        )
    }()

    // MARK: - Audio recording state

    private var audioRecorder: AVAudioRecorder?
    private var recorderDelegate: RecorderDelegate?

    // MARK: - Lifecycle

    func refreshStatus() {
        status = FileManager.default.fileExists(atPath: modelPath)
            ? "Ready."
            : "Model missing at \(modelPath). Run `make download-model`, then `make dev i`."
        if chatHistory.isEmpty { setupSystemMessage() }
    }

    /// Cancel in-flight streaming. Partial text already received is kept in the UI and
    /// committed to history when native cancel completes.
    func stopGeneration() {
        userCancelled.set(true)
        inferenceEpoch.increment()
        cachedConnector?.cancel()
        busy = false
        status = "Cancelled."
    }

    // MARK: - Text / multimodal send

    func send(_ userText: String, image: UIImage? = nil) {
        let text = userText.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !text.isEmpty || image != nil else { return }
        guard FileManager.default.fileExists(atPath: modelPath) else { refreshStatus(); return }

        var parts: [ContentPart] = []
        if !text.isEmpty {
            parts.append(ContentPart(type: .text, text: text))
        }
        if let img = image, let jpegData = img.jpegData(compressionQuality: 0.8) {
            parts.append(MediaContentParts.fromImageBytes(jpegData))
        }

        let userMsg = ChatMessage(role: .user, parts: parts, toolResults: [], metadata: [:])
        lines.append(ChatLine(tag: "user", text: text, image: image))
        dispatchMessage(userMsg)
    }

    // MARK: - Audio recording

    func startRecording() {
        AVAudioSession.sharedInstance().requestRecordPermission { [weak self] granted in
            guard granted, let self else { return }
            DispatchQueue.main.async { self.doStartRecording() }
        }
    }

    private func doStartRecording() {
        let url = FileManager.default.temporaryDirectory
            .appendingPathComponent("ck_audio_input.wav")
        // LiteRT-LM requires 16 kHz mono WAV (PCM). kAudioFormatLinearPCM with .wav
        // extension makes AVAudioRecorder produce a valid RIFF/WAV file directly.
        let settings: [String: Any] = [
            AVFormatIDKey: Int(kAudioFormatLinearPCM),
            AVSampleRateKey: 16000.0,
            AVNumberOfChannelsKey: 1,
            AVLinearPCMBitDepthKey: 16,
            AVLinearPCMIsFloatKey: false,
            AVLinearPCMIsBigEndianKey: false,
            AVLinearPCMIsNonInterleaved: false
        ]
        do {
            let session = AVAudioSession.sharedInstance()
            try session.setCategory(.record, mode: .default)
            try session.setActive(true)
            let recorder = try AVAudioRecorder(url: url, settings: settings)
            let delegate = RecorderDelegate { [weak self] recordedURL, success in
                Task { @MainActor [weak self] in self?.sendRecordedAudio(url: recordedURL, success: success) }
            }
            recorder.delegate = delegate
            recorderDelegate = delegate
            audioRecorder = recorder
            recorder.record()
            isRecording = true
            status = "Recording… tap mic to stop"
        } catch {
            status = "Mic error: \(error.localizedDescription)"
        }
    }

    func stopRecordingAndSend() {
        guard let recorder = audioRecorder else { return }
        recorder.stop()  // triggers audioRecorderDidFinishRecording when file is fully written
        isRecording = false
        audioRecorder = nil
    }

    private func sendRecordedAudio(url: URL, success: Bool) {
        recorderDelegate = nil
        guard success else { status = "Recording failed"; return }
        guard FileManager.default.fileExists(atPath: url.path) else {
            status = "Audio file missing"
            return
        }
        guard FileManager.default.fileExists(atPath: modelPath) else { refreshStatus(); return }

        guard let wavData = try? Data(contentsOf: url) else {
            status = "Failed to read recorded audio"
            return
        }
        let userMsg = ChatMessage(
            role: .user,
            parts: [MediaContentParts.fromAudioBytes(wavData)],
            toolResults: [],
            metadata: [:]
        )
        lines.append(ChatLine(tag: "user", text: "[Audio]"))
        dispatchMessage(userMsg)
    }

    // MARK: - Streaming helpers

    private static func parseArgsJson(_ raw: String) -> [String: String] {
        guard !raw.isEmpty,
              let data = raw.data(using: .utf8),
              let obj = try? JSONSerialization.jsonObject(with: data) as? [String: Any]
        else { return raw.isEmpty ? [:] : ["_raw": raw] }
        return obj.mapValues { "\($0)" }
    }

    private static func buildStreamResult(
        text: String,
        toolCalls: [Int32: (id: String, name: String, args: String)],
        finishReason: FinishReason?,
        metadata: [String: String],
        usage: TokenUsage?
    ) -> InferenceResult {
        if !toolCalls.isEmpty, finishReason == .toolCall {
            let sorted = toolCalls.sorted { $0.key < $1.key }
            let calls = sorted.map { (_, tc) in
                ToolCall(id: tc.id, name: tc.name, arguments: parseArgsJson(tc.args))
            }
            var meta = metadata
            let jsonArr = sorted.map { (_, tc) -> [String: Any] in
                [
                    JsonKeys.type: JsonKeys.typeValueFunction,
                    JsonKeys.id: tc.id,
                    JsonKeys.function: [JsonKeys.name: tc.name, JsonKeys.arguments: tc.args],
                ]
            }
            if let data = try? JSONSerialization.data(withJSONObject: jsonArr),
               let str = String(data: data, encoding: .utf8) {
                meta[MetadataKeys.toolCalls] = str
            }
            return InferenceResult(text: text, finishReason: .toolCall, usage: usage, toolCalls: calls, metadata: meta)
        }
        let fr = finishReason ?? (text.isEmpty ? .other : .stop)
        return InferenceResult(text: text, finishReason: fr, usage: usage, toolCalls: [], metadata: metadata)
    }

    private func streamFirst(
        connector: LiteRtLmChatCompletion,
        history: [ChatMessage],
        exec: ExecutionSettings
    ) async -> (InferenceResult, String) {
        return await withCheckedContinuation { continuation in
            var textBuffer = ""
            var toolCallMap: [Int32: (id: String, name: String, args: String)] = [:]
            var lastFinishReason: FinishReason? = nil
            var lastMetadata: [String: String] = [:]
            var firstChunkTime: Date? = nil
            var tokenCount = 0
            var computedMetrics = ""
            var resumed = false
            let cancelFlag = userCancelled

            func resumeCancelled() {
                let result = ChatViewModel.buildStreamResult(
                    text: textBuffer,
                    toolCalls: toolCallMap,
                    finishReason: .cancelled,
                    metadata: lastMetadata,
                    usage: nil
                )
                continuation.resume(returning: (result, computedMetrics))
            }

            let collector = StreamCollector(
                chunk: { [weak self] chunk in
                    if !chunk.text.isEmpty {
                        if firstChunkTime == nil { firstChunkTime = Date() }
                        tokenCount += 1
                        textBuffer += chunk.text
                        let snapshot = textBuffer
                        Task { @MainActor [weak self] in self?.streamingText = snapshot }
                    }
                    if let tcc = chunk.toolCallChunk {
                        var entry = toolCallMap[tcc.index] ?? (id: tcc.id ?? "", name: tcc.name ?? "", args: "")
                        if let id = tcc.id, !id.isEmpty { entry.id = id }
                        if let name = tcc.name, !name.isEmpty { entry.name = name }
                        entry.args += tcc.argumentsDelta
                        toolCallMap[tcc.index] = entry
                    }
                    if let fr = chunk.finishReason { lastFinishReason = fr }
                    if !chunk.metadata.isEmpty { lastMetadata = chunk.metadata }
                },
                complete: { usage in
                    guard !resumed else { return }
                    resumed = true
                    if cancelFlag.get() || lastFinishReason == .cancelled {
                        resumeCancelled()
                        return
                    }
                    if let start = firstChunkTime {
                        let elapsed = Date().timeIntervalSince(start)
                        let tps = elapsed > 0 ? Double(tokenCount) / elapsed : 0
                        computedMetrics = String(format: "%d tok · %.1f tok/s", tokenCount, tps)
                    }
                    let result = ChatViewModel.buildStreamResult(
                        text: textBuffer, toolCalls: toolCallMap,
                        finishReason: lastFinishReason, metadata: lastMetadata, usage: usage
                    )
                    continuation.resume(returning: (result, computedMetrics))
                },
                error: { message in
                    guard !resumed else { return }
                    resumed = true
                    if cancelFlag.get()
                        || lastFinishReason == .cancelled
                        || Self.isStreamingCancelledMessage(message) {
                        resumeCancelled()
                        return
                    }
                    continuation.resume(returning: (InferenceResult(
                        text: "", finishReason: .other, usage: nil, toolCalls: [],
                        metadata: [MetadataKeys.error: message]
                    ), ""))
                }
            )

            self.streamListener = collector
            connector.runCompletionStreaming(history: history, settings: exec, listener: collector)
        }
    }

    // MARK: - Shared inference dispatch

    private func dispatchMessage(_ userMsg: ChatMessage) {
        busy = true
        streamingText = nil
        truncationNotice = nil
        status = "Running on-device inference…"
        let isAudio = userMsg.parts.first?.type == .audio
        let hasImage = userMsg.parts.contains { $0.type == .image }

        // Store text-only placeholder for audio and image messages — re-sending raw bytes on
        // every turn causes "less images/audio than expected" errors from the C++ prompt counter.
        let historyMsg: ChatMessage
        if isAudio {
            historyMsg = makeTextMessage(role: .user, text: "[Audio]")
        } else if hasImage {
            let text = userMsg.parts.first(where: { $0.type == .text })?.text ?? "[Image]"
            historyMsg = makeTextMessage(role: .user, text: text)
        } else {
            historyMsg = userMsg
        }
        chatHistory.append(historyMsg)

        if cachedConnector == nil {
            let settings = AiSettings(
                modelPath: modelPath,
                accelerator: .auto,
                numThreads: 4,
                enableVision: true,
                enableAudio: true,
                visionAccelerator: .gpu,
                audioAccelerator: .cpu,
                allowFallback: true,
                waitTimeoutSeconds: 120,
                maxBatchSize: 1,
                normalizeEmbeddings: true,
                historyOverflowPolicy: .rollingWindow
            )
            cachedConnector = LiteRtLm.makeChatCompletion(modelPath: modelPath, settings: settings) as! LiteRtLmChatCompletion
        }
        let connector = cachedConnector!
        let tools: [ToolDefinition] = toolsEnabled ? [weatherTool] : []
        let exec = ExecutionSettings(
            temperature: 0.2,
            maxTokens: 512,
            topP: 0.95,
            stopSequences: [],
            candidateCount: 1,
            tools: tools,
            toolChoice: nil,
            constrainedDecoding: nil,
            enableThinking: thinkingEnabled
        )

        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }
            let epoch = inferenceEpoch.increment()
            userCancelled.set(false)
            var history = await MainActor.run { self.chatHistory }
            // Restore real message (with bytes) as the last entry for this request.
            if isAudio || hasImage { history[history.count - 1] = userMsg }
            var iterations = 0
            let maxIterations = 5

            while iterations < maxIterations {
                iterations += 1

                let result: InferenceResult
                var iterMetrics = ""
                if iterations == 1 {
                    (result, iterMetrics) = await self.streamFirst(connector: connector, history: history, exec: exec)
                } else {
                    let r = connector.runCompletion(history: history, settings: exec)
                    if r.finishReason == .other {
                        let errMsg = r.metadata[MetadataKeys.error] ?? "inference failed"
                        await MainActor.run {
                            self.streamingText = nil
                            self.lines.append(ChatLine(tag: "error", text: errMsg))
                            self.busy = false
                            self.refreshStatus()
                        }
                        return
                    }
                    result = r
                }

                if !shouldApplyInferenceResult(epoch: epoch, result: result) {
                    await MainActor.run { self.streamingText = nil }
                    return
                }

                if result.finishReason == .cancelled {
                    let metricsSnapshot = iterMetrics
                    await MainActor.run {
                        self.commitAssistantTurn(result: result, metrics: metricsSnapshot)
                        self.busy = false
                        self.refreshStatus()
                    }
                    return
                }

                guard result.finishReason == .toolCall, !result.toolCalls.isEmpty else {
                    let finalText = result.text.isEmpty ? "(empty response)" : result.text
                    let metricsSnapshot = iterMetrics
                    let truncated = result.metadata[MetadataKeys.truncated] == MetadataValues.valueTrue
                    await MainActor.run {
                        self.commitAssistantTurn(
                            result: InferenceResult(
                                text: finalText,
                                finishReason: result.finishReason,
                                usage: result.usage,
                                toolCalls: [],
                                metadata: result.metadata
                            ),
                            metrics: metricsSnapshot
                        )
                        if truncated {
                            self.truncationNotice =
                                "Context trimmed to fit the model window (older turns removed)."
                        }
                        self.busy = false
                        self.refreshStatus()
                    }
                    return
                }

                await MainActor.run { self.streamingText = nil }

                let assistantToolMsg = makeAssistantToolCallMessage(metadata: result.metadata)
                history.append(assistantToolMsg)
                await MainActor.run { self.chatHistory.append(assistantToolMsg) }

                for call in result.toolCalls {
                    let callDesc = "\(call.name)(\(call.arguments.map { "\($0.key)=\($0.value)" }.joined(separator: ", ")))"
                    await MainActor.run { self.lines.append(ChatLine(tag: "tool_call", text: callDesc)) }

                    let resultJson = fakeWeather(args: call.arguments)
                    await MainActor.run { self.lines.append(ChatLine(tag: "tool_result", text: resultJson)) }

                    let toolResultMsg = makeToolResultMessage(callId: call.id, name: call.name, resultJson: resultJson)
                    history.append(toolResultMsg)
                    await MainActor.run { self.chatHistory.append(toolResultMsg) }
                }
            }

            if epoch == inferenceEpoch.get() {
                await MainActor.run {
                    self.streamingText = nil
                    self.lines.append(ChatLine(tag: "error", text: "Max tool iterations reached"))
                    self.busy = false
                    self.refreshStatus()
                }
            }
        }
    }

    private func shouldApplyInferenceResult(epoch: Int, result: InferenceResult) -> Bool {
        if epoch == inferenceEpoch.get() { return true }
        return result.finishReason == .cancelled
    }

    // MARK: - Helpers

    private func setupSystemMessage() {
        chatHistory = [makeTextMessage(role: .system, text: "You are a helpful assistant.")]
    }

    func makeTextMessage(role: ChatRole, text: String) -> ChatMessage {
        let part = ContentPart(type: .text, text: text)
        return ChatMessage(role: role, parts: [part], toolResults: [], metadata: [:])
    }

    /// Persists a completed or partial assistant reply to the transcript and model history.
    private func commitAssistantTurn(result: InferenceResult, metrics: String) {
        let answer = result.text
        guard !answer.isEmpty else {
            streamingText = nil
            return
        }
        if let thinking = result.metadata[MetadataKeys.thinking], !thinking.isEmpty {
            lines.append(ChatLine(tag: "thinking", text: thinking))
        }
        lines.append(ChatLine(tag: "assistant", text: answer, metrics: metrics))
        chatHistory.append(makeTextMessage(role: .assistant, text: answer))
        streamingText = nil
    }

    private static func isStreamingCancelledMessage(_ message: String) -> Bool {
        message.localizedCaseInsensitiveContains("streaming cancelled")
    }
}

// MARK: - AVAudioRecorderDelegate bridge (NSObject required by ObjC protocol)

private final class RecorderDelegate: NSObject, AVAudioRecorderDelegate {
    private let handler: @Sendable (URL, Bool) -> Void
    init(_ handler: @escaping @Sendable (URL, Bool) -> Void) { self.handler = handler }
    func audioRecorderDidFinishRecording(_ recorder: AVAudioRecorder, successfully flag: Bool) {
        handler(recorder.url, flag)
    }
}

// MARK: - Free helpers (called from Task.detached)

func makeAssistantToolCallMessage(metadata: [String: String]) -> ChatMessage {
    let part = ContentPart(type: .text, text: "")
    return ChatMessage(role: .assistant, parts: [part], toolResults: [], metadata: metadata)
}

func makeToolResultMessage(callId: String, name: String, resultJson: String) -> ChatMessage {
    let part = ContentPart(type: .text, text: "")
    let result = ToolResult(callId: callId, name: name, result: resultJson, isError: false)
    return ChatMessage(role: .tool, parts: [part], toolResults: [result], metadata: [:])
}

func fakeWeather(args: [String: String]) -> String {
    let location = args["location"] ?? "Unknown"
    let unit = args["unit"] ?? "celsius"
    let conditions = ["Sunny", "Partly cloudy", "Cloudy", "Light rain", "Clear skies", "Overcast", "Breezy"]
    let baseTemps: [String: Int] = [
        "london": 14, "mumbai": 28, "new york": 18, "tokyo": 22, "paris": 16,
    ]
    let baseC = baseTemps[location.lowercased()] ?? 20
    let tempC = baseC + Int.random(in: -5...5)
    let humidity = Int.random(in: 55...85)
    let cond = conditions.randomElement()!
    let temp = unit == "fahrenheit" ? (tempC * 9 / 5 + 32) : tempC
    return #"{"location":"\#(location)","temperature":"\#(temp)","unit":"\#(unit)","condition":"\#(cond)","humidity":"\#(humidity)%"}"#
}
