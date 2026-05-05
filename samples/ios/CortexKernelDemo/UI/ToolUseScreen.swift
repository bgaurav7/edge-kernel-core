// ToolUseScreen.swift — manual test UI for Epic 6 Tool Use.

@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import SwiftUI

// MARK: - ViewModel

final class ToolUseScreenViewModel: ObservableObject, @unchecked Sendable {
    @Published var lines: [ToolLine] = []
    @Published var status: String    = ""
    @Published var busy: Bool        = false

    private var chatHistory: [ChatMessage] = []
    private var connector: LiteRtLmChatCompletion?
    private var selectedTools: [ToolDefinition] = [ToolCatalog.getWeather]

    func load(config: ResolvedConfig) {
        let relativePath = config.model == "default"
            ? "litertlm/gemma-4-E2B-it.litertlm"
            : config.model
        let path = ModelPathResolver.resolve(relativePath)
        guard FileManager.default.fileExists(atPath: path) else {
            status = "Model not found at \(path)"
            return
        }
        let settings = LiteRtLmSettings(
            modelPath:              path,
            accelerator:            .auto,
            numThreads:             4,
            enableVision:           false,
            enableAudio:            false,
            visionAccelerator:      .gpu,
            audioAccelerator:       .cpu,
            allowFallback:          true,
            waitTimeoutSeconds:     120,
            maxBatchSize:           1,
            normalizeEmbeddings:    true,
            historyOverflowPolicy:  .rollingWindow
        )
        connector = LiteRtLmChatCompletion(modelId: path, settings: settings)
        setupSystem()
        status = "Ready — try: What is the weather in London?"
    }

    func selectTools(names: String) {
        let toolNames = names.split(separator: ",").map { String($0) }
        selectedTools = ToolCatalog.toolsFor(names: toolNames)
    }

    func send(_ userText: String) {
        guard !userText.isEmpty, let connector else { return }
        busy = true
        status = "Running on-device inference…"
        lines.append(ToolLine(tag: "user", text: userText))

        let userPart = ContentPart(type: .text, text: userText, metadata: [:])
        chatHistory.append(ChatMessage(role: .user, parts: [userPart], toolResults: [], metadata: [:]))

        let tools = selectedTools
        let exec = ExecutionSettings(
            temperature:         0.2,
            maxTokens:           512,
            topP:                0.95,
            stopSequences:       [],
            candidateCount:      1,
            tools:               tools,
            toolChoice:          nil,
            constrainedDecoding: nil
        )

        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }

            var history    = await MainActor.run { self.chatHistory }
            var iterations = 0
            let maxIter    = 5

            while iterations < maxIter {
                iterations += 1
                let result = connector.runCompletion(history: history, settings: exec)

                guard result.finishReason == .toolCall, !result.toolCalls.isEmpty else {
                    let text = result.text.isEmpty ? "(empty response)" : result.text
                    let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines)
                    let assistPart = ContentPart(type: .text, text: trimmed, metadata: [:])
                    let assistMsg  = ChatMessage(role: .assistant, parts: [assistPart], toolResults: [], metadata: [:])
                    await MainActor.run {
                        self.lines.append(ToolLine(tag: "assistant", text: trimmed))
                        self.chatHistory.append(assistMsg)
                        self.busy   = false
                        self.status = "Done."
                    }
                    return
                }

                // Append assistant tool-call turn
                let assistMetaPart = ContentPart(type: .text, text: "", metadata: [:])
                let assistToolMsg  = ChatMessage(role: .assistant, parts: [assistMetaPart], toolResults: [], metadata: result.metadata)
                history.append(assistToolMsg)
                await MainActor.run { self.chatHistory.append(assistToolMsg) }

                // Process each tool call
                for call in result.toolCalls {
                    let callDesc = "\(call.name)(\(call.arguments.map { "\($0.key)=\($0.value)" }.joined(separator: ", ")))"
                    await MainActor.run { self.lines.append(ToolLine(tag: "tool_call", text: callDesc)) }

                    let resultJson = ToolCatalog.fakeResult(name: call.name, arguments: call.arguments)
                    await MainActor.run { self.lines.append(ToolLine(tag: "tool_result", text: resultJson)) }

                    let toolResult = ToolResult(callId: call.id, name: call.name, result: resultJson, isError: false)
                    let resultPart = ContentPart(type: .text, text: "", metadata: [:])
                    let toolMsg    = ChatMessage(role: .tool, parts: [resultPart], toolResults: [toolResult], metadata: [:])
                    history.append(toolMsg)
                    await MainActor.run { self.chatHistory.append(toolMsg) }
                }
            }

            await MainActor.run {
                self.lines.append(ToolLine(tag: "error", text: "Max tool iterations reached"))
                self.busy   = false
                self.status = "Max iterations."
            }
        }
    }

    func clear() {
        lines       = []
        chatHistory = []
        setupSystem()
        status = "Cleared."
    }

    private func setupSystem() {
        let part = ContentPart(type: .text, text: "You are a helpful assistant. Use tools when appropriate.", metadata: [:])
        chatHistory = [ChatMessage(role: .system, parts: [part], toolResults: [], metadata: [:])]
    }
}

// MARK: - View

struct ToolUseScreen: View {
    @StateObject private var vm = ToolUseScreenViewModel()
    @State private var input    = ""
    @State private var selectedToolsKey = "get_weather"

    let config: ResolvedConfig

    private let toolChoices = ["get_weather", "get_weather,get_time"]

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            toolPicker
            transcriptArea
            statusRow
            inputRow
        }
        .padding()
        .onAppear { vm.load(config: config) }
    }

    private var toolPicker: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text("Tools").font(.caption).foregroundColor(.secondary)
            Picker("Tools", selection: $selectedToolsKey) {
                ForEach(toolChoices, id: \.self) { choice in
                    Text(choice).tag(choice)
                }
            }
            .pickerStyle(.segmented)
            .disabled(vm.busy)
            .onChange(of: selectedToolsKey) { _, newValue in
                vm.selectTools(names: newValue)
            }
        }
    }

    private var transcriptArea: some View {
        ScrollViewReader { proxy in
            ScrollView {
                LazyVStack(alignment: .leading, spacing: 8) {
                    ForEach(vm.lines) { line in lineView(for: line) }
                    Color.clear.frame(height: 1).id("bottom")
                }
                .padding(.horizontal, 4)
            }
            .frame(maxWidth: .infinity, minHeight: 200)
            .overlay(RoundedRectangle(cornerRadius: 8).stroke(Color.secondary.opacity(0.3)))
            .onChange(of: vm.lines.count) { proxy.scrollTo("bottom", anchor: .bottom) }
        }
    }

    @ViewBuilder
    private var statusRow: some View {
        if !vm.status.isEmpty {
            HStack(spacing: 8) {
                if vm.busy { ProgressView().scaleEffect(0.7) }
                Text(vm.status).font(.caption).foregroundColor(.secondary)
            }
        }
    }

    private var inputRow: some View {
        HStack(alignment: .bottom, spacing: 8) {
            TextField("Ask about weather or time…", text: $input, axis: .vertical)
                .textFieldStyle(.roundedBorder)
                .lineLimit(1...4)
                .disabled(vm.busy)
            Button("Send") {
                let text = input.trimmingCharacters(in: .whitespacesAndNewlines)
                input = ""
                vm.send(text)
            }
            .disabled(vm.busy || input.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty)
            .buttonStyle(.borderedProminent)
            Button("Clear") { vm.clear() }
                .disabled(vm.busy)
                .buttonStyle(.bordered)
        }
    }

    @ViewBuilder
    private func lineView(for line: ToolLine) -> some View {
        HStack(alignment: .top, spacing: 6) {
            Text(tagLabel(line.tag))
                .font(.system(size: 10, weight: .semibold))
                .foregroundStyle(tagColor(line.tag))
                .frame(width: 52, alignment: .leading)
            Text(line.text)
                .font(tagMono(line.tag)
                      ? .system(.caption, design: .monospaced)
                      : .caption)
                .foregroundStyle(Color.primary)
                .frame(maxWidth: .infinity, alignment: .leading)
        }
    }

    private func tagLabel(_ tag: String) -> String {
        switch tag {
        case "user":        return "[You]"
        case "assistant":   return "[AI]"
        case "tool_call":   return "[Call]"
        case "tool_result": return "[Result]"
        default:            return "[Error]"
        }
    }

    private func tagColor(_ tag: String) -> Color {
        switch tag {
        case "user":        return Color(red: 0.086, green: 0.396, blue: 0.753)
        case "assistant":   return Color(red: 0.180, green: 0.490, blue: 0.196)
        case "tool_call":   return Color(red: 0.902, green: 0.318, blue: 0.0)
        case "tool_result": return Color(red: 0.961, green: 0.498, blue: 0.090)
        default:            return .red
        }
    }

    private func tagMono(_ tag: String) -> Bool {
        tag == "tool_call" || tag == "tool_result"
    }
}
