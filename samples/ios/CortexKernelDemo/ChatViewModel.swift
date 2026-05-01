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

private let kModelRelativePath = "litertlm/gemma-4-E2B-it.litertlm"

// MARK: - Display line

struct ChatLine: Identifiable {
    let id = UUID()
    let tag: String    // "user" | "assistant" | "tool_call" | "tool_result" | "error"
    let text: String
}

typealias ToolLine = ChatLine

// MARK: - ViewModel

final class ChatViewModel: ObservableObject, @unchecked Sendable {
    @Published var lines: [ChatLine] = []
    @Published var status: String = ""
    @Published var busy: Bool = false
    @Published var toolsEnabled: Bool = true
    @Published var isRecording: Bool = false

    private var chatHistory: [ChatMessage] = []

    private var modelPath: String {
        let doc = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask).first!
        return doc.appendingPathComponent(kModelRelativePath).path
    }

    private let weatherTool: ToolDefinition = {
        let locationParam = ToolParameter(
            name: "location",
            description: "City or place name, e.g. London",
            type: .string,
            required: true,
            enumValues: []
        )
        let unitParam = ToolParameter(
            name: "unit",
            description: "Temperature unit",
            type: .string,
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

    // MARK: - Text send

    func send(_ userText: String) {
        guard !userText.isEmpty else { return }
        guard FileManager.default.fileExists(atPath: modelPath) else { refreshStatus(); return }

        let part = ContentPart(type: .text, text: userText, metadata: [:])
        let userMsg = ChatMessage(role: .user, parts: [part], toolResults: [], metadata: [:])
        lines.append(ChatLine(tag: "user", text: userText))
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

        let part = ContentPart(type: .audio, audioUrl: url.path, metadata: [:])
        let userMsg = ChatMessage(role: .user, parts: [part], toolResults: [], metadata: [:])
        lines.append(ChatLine(tag: "user", text: "[Audio]"))
        dispatchMessage(userMsg)
    }

    // MARK: - Shared inference dispatch

    private func dispatchMessage(_ userMsg: ChatMessage) {
        busy = true
        status = "Running on-device inference…"
        // Audio in past history causes empty responses — store a text placeholder instead
        let isAudio = userMsg.parts.first?.type == .audio
        chatHistory.append(isAudio ? makeTextMessage(role: .user, text: "[Audio]") : userMsg)

        let settings = LiteRtLmSettings(
            modelPath: modelPath,
            accelerator: .auto,
            numThreads: 4,
            enableVision: false,
            enableAudio: true,
            visionAccelerator: .gpu,
            audioAccelerator: .cpu,
            allowFallback: true,
            waitTimeoutSeconds: 120,
            maxBatchSize: 1,
            normalizeEmbeddings: true
        )
        let connector = LiteRtLmChatCompletion(modelId: modelPath, settings: settings)
        let tools: [ToolDefinition] = toolsEnabled ? [weatherTool] : []
        let exec = ExecutionSettings(
            temperature: 0.2,
            maxTokens: 512,
            topP: 0.95,
            stopSequences: [],
            candidateCount: 1,
            tools: tools,
            toolChoice: nil,
            constrainedDecoding: nil
        )

        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }
            var history = await MainActor.run { self.chatHistory }
            // Restore real audio part for the current request (history stores text placeholder)
            if isAudio { history[history.count - 1] = userMsg }
            var iterations = 0
            let maxIterations = 5

            while iterations < maxIterations {
                iterations += 1
                let result = connector.runCompletion(history: history, settings: exec)

                guard result.finishReason == .toolCall, !result.toolCalls.isEmpty else {
                    let finalText = result.text.isEmpty ? "(empty response)" : result.text
                    await MainActor.run {
                        self.lines.append(ChatLine(tag: "assistant", text: finalText))
                        self.chatHistory.append(self.makeTextMessage(role: .assistant, text: finalText))
                        self.busy = false
                        self.refreshStatus()
                    }
                    return
                }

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

            await MainActor.run {
                self.lines.append(ChatLine(tag: "error", text: "Max tool iterations reached"))
                self.busy = false
                self.refreshStatus()
            }
        }
    }

    // MARK: - Helpers

    private func setupSystemMessage() {
        chatHistory = [makeTextMessage(role: .system, text: "You are a helpful assistant.")]
    }

    func makeTextMessage(role: ChatRole, text: String) -> ChatMessage {
        let part = ContentPart(type: .text, text: text, metadata: [:])
        return ChatMessage(role: role, parts: [part], toolResults: [], metadata: [:])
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
    let part = ContentPart(type: .text, text: "", metadata: [:])
    return ChatMessage(role: .assistant, parts: [part], toolResults: [], metadata: metadata)
}

func makeToolResultMessage(callId: String, name: String, resultJson: String) -> ChatMessage {
    let part = ContentPart(type: .text, text: "", metadata: [:])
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
