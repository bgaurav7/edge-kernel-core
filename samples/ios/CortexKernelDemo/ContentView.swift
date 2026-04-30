//
//  ContentView.swift
//  CortexKernelDemo
//
//  On-device streaming chat via LiteRT-LM. The run script stages the model under
//  Documents/litertlm/ before launch (see scripts/run-sample-ios.sh).
//
//  Threading note: runCompletionStreaming returns immediately. The StreamingListener
//  callbacks (onChunk, onComplete, onError) are invoked on LiteRT-LM's internal
//  thread — not the main thread. ViewModel dispatches back to MainActor for UI updates.
//

import CortexKernelAiLiteRtLm
import CortexKernelCore
import SwiftUI

private let kModelRelativePath = "litertlm/gemma-4-E2B-it.litertlm"

// MARK: - ViewModel

@MainActor
final class ChatViewModel: ObservableObject {
    @Published var lines: [(role: String, text: String)] = []
    @Published var status: String = ""
    @Published var busy: Bool = false

    private var modelPath: String {
        let doc = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask).first!
        return doc.appendingPathComponent(kModelRelativePath).path
    }

    var transcript: String {
        if lines.isEmpty { return "Send a message to run on-device LiteRT chat." }
        return lines.map { "\($0.role): \($0.text)" }.joined(separator: "\n\n")
    }

    func refreshStatus() {
        status = FileManager.default.fileExists(atPath: modelPath)
            ? "Ready. Model: \(modelPath)"
            : "Model missing at \(modelPath). Run `make download-model`, then `make dev i`."
    }

    func send(_ userText: String) {
        guard !userText.isEmpty else { return }
        guard FileManager.default.fileExists(atPath: modelPath) else {
            refreshStatus()
            return
        }

        busy = true
        status = "Streaming on-device inference…"
        lines.append((role: "user", text: userText))
        lines.append((role: "assistant", text: ""))  // streaming placeholder

        let settings = LiteRtLmSettings(
            modelPath: modelPath,
            accelerator: .auto,
            numThreads: 4,
            enableVision: false,
            enableAudio: false,
            visionAccelerator: .gpu,
            audioAccelerator: .cpu,
            allowFallback: true,
            waitTimeoutSeconds: 120,
            maxBatchSize: 1,
            normalizeEmbeddings: true)
        let connector = LiteRtLmChatCompletion(modelId: modelPath, settings: settings)

        let exec = ExecutionSettings(
            temperature: 0.2,
            maxTokens: 256,
            topP: 0.95,
            stopSequences: [],
            candidateCount: 1,
            tools: [],
            toolChoice: nil,
            constrainedDecoding: nil)

        let historyForCompletion = lines.dropLast()
        let history = Self.buildChatHistory(from: Array(historyForCompletion))

        // runCompletionStreaming returns immediately; callbacks arrive on LiteRT-LM thread
        connector.runCompletionStreaming(
            history: history,
            settings: exec,
            listener: StreamingListenerImpl(viewModel: self))
    }

    // Called by StreamingListenerImpl from any thread — must be on MainActor
    func appendChunk(_ delta: String) {
        guard !lines.isEmpty, lines.last?.role == "assistant" else { return }
        lines[lines.count - 1].text += delta
    }

    func finishStreaming() {
        busy = false
        if lines.last?.text.isEmpty == true {
            lines[lines.count - 1].text = "(empty response)"
        }
        refreshStatus()
    }

    func failStreaming(_ message: String) {
        busy = false
        if !lines.isEmpty, lines.last?.role == "assistant" {
            lines[lines.count - 1].text = "Error: \(message)"
        }
        refreshStatus()
    }

    private static func buildChatHistory(from lines: [(role: String, text: String)]) -> [ChatMessage] {
        lines.map { line in
            let role: ChatRole = line.role == "assistant" ? .assistant : .user
            let part = ContentPart(type: .text, text: line.text, metadata: [:])
            return ChatMessage(role: role, parts: [part], toolResults: [], metadata: [:])
        }
    }
}

// MARK: - StreamingListener bridge

// Callbacks arrive on LiteRT-LM's internal thread — marshal everything to MainActor.
private final class StreamingListenerImpl: StreamingListener {
    private weak var viewModel: ChatViewModel?

    init(viewModel: ChatViewModel) {
        self.viewModel = viewModel
    }

    func onChunk(chunk: StreamChunk) {
        let delta = chunk.text
        Task { @MainActor [weak viewModel] in
            viewModel?.appendChunk(delta)
        }
    }

    func onComplete(usage: TokenUsage?) {
        Task { @MainActor [weak viewModel] in
            viewModel?.finishStreaming()
        }
    }

    func onError(message: String) {
        Task { @MainActor [weak viewModel] in
            viewModel?.failStreaming(message)
        }
    }
}

// MARK: - Chat View (tab)

struct ChatView: View {
    @StateObject private var viewModel = ChatViewModel()
    @State private var input = ""

    var body: some View {
        NavigationStack {
            VStack(alignment: .leading, spacing: 10) {
                ScrollViewReader { proxy in
                    ScrollView {
                        Text(viewModel.transcript)
                            .frame(maxWidth: .infinity, alignment: .leading)
                            .textSelection(.enabled)
                            .font(.body)
                            .id("bottom")
                            .onChange(of: viewModel.transcript) { _ in
                                proxy.scrollTo("bottom", anchor: .bottom)
                            }
                    }
                }
                Text(viewModel.status)
                    .font(.caption)
                    .foregroundStyle(.secondary)
                HStack(alignment: .bottom) {
                    TextField("Message", text: $input, axis: .vertical)
                        .textFieldStyle(.roundedBorder)
                        .lineLimit(1...4)
                        .disabled(viewModel.busy)
                    Button(viewModel.busy ? "…" : "Send") {
                        let text = input.trimmingCharacters(in: .whitespacesAndNewlines)
                        input = ""
                        viewModel.send(text)
                    }
                    .disabled(viewModel.busy || input.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty)
                }
            }
            .padding()
            .onAppear { viewModel.refreshStatus() }
            .navigationTitle("Chat")
            .navigationBarTitleDisplayMode(.large)
        }
    }
}

// MARK: - Root TabView

struct ContentView: View {
    var body: some View {
        TabView {
            MainScreen()
                .tabItem { Label("Tests", systemImage: "checkmark.rectangle.stack") }
            ChatView()
                .tabItem { Label("Chat", systemImage: "bubble.left.and.bubble.right") }
            ToolCallingView()
                .tabItem { Label("Tools", systemImage: "wrench.and.screwdriver") }
            NavigationStack { StructuredOutputView() }
                .tabItem { Label("Structured", systemImage: "curlybraces") }
        }
    }
}

#Preview {
    ContentView()
}
