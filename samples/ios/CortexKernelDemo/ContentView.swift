//
//  ContentView.swift
//  CortexKernelDemo
//
//  On-device chat via LiteRT-LM (`LiteRtChatCompletion`). The run script stages the model under
//  Documents/litertlm/ before launch (see scripts/run-sample-ios.sh).
//

import CortexKernelAiLiteRtLm
import CortexKernelCore
import SwiftUI

private let kModelRelativePath = "litertlm/gemma-4-E2B-it.litertlm"

struct ContentView: View {
    @State private var lines: [(role: String, text: String)] = []
    @State private var input = ""
    @State private var status = ""
    @State private var busy = false

    private var modelPath: String {
        let doc = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask).first!
        return doc.appendingPathComponent(kModelRelativePath).path
    }

    private var transcript: String {
        if lines.isEmpty {
            return "Send a message to run on-device LiteRT chat."
        }
        return lines.map { "\($0.role): \($0.text)" }.joined(separator: "\n\n")
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            ScrollView {
                Text(transcript)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .textSelection(.enabled)
                    .font(.body)
            }
            Text(status)
                .font(.caption)
                .foregroundStyle(.secondary)
            HStack(alignment: .bottom) {
                TextField("Message", text: $input, axis: .vertical)
                    .textFieldStyle(.roundedBorder)
                    .lineLimit(1...4)
                    .disabled(busy)
                Button("Send") {
                    send()
                }
                .disabled(busy || input.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty)
            }
        }
        .padding()
        .onAppear {
            refreshStatus()
        }
    }

    private func refreshStatus() {
        if FileManager.default.fileExists(atPath: modelPath) {
            status = "Ready. Model: \(modelPath)"
        } else {
            status =
                "Model missing at \(modelPath). Run `make download-model`, then `make dev i`."
        }
    }

    private func send() {
        let userText = input.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !userText.isEmpty else {
            return
        }
        guard FileManager.default.fileExists(atPath: modelPath) else {
            refreshStatus()
            return
        }

        busy = true
        status = "Running on-device inference…"
        lines.append((role: "user", text: userText))
        input = ""

        let pathCopy = modelPath
        let historyLines = lines

        // Runs on the main actor to match the Swift linkage model of the Gluecodium
        // xcframeworks (async/Sendable backgrounds currently fail to link). Keep work
        // in one shot; for production, move this behind a tiny non-Swift worker.
        let assistantText = Self.runCompletionSync(modelPath: pathCopy, historyLines: historyLines)
        lines.append((role: "assistant", text: assistantText))
        busy = false
        refreshStatus()
    }

    /// Blocking LiteRT chat completion (call off the UI thread in a future revision).
    private static func runCompletionSync(modelPath: String, historyLines: [(role: String, text: String)]) -> String {
        let settings = LiteRtSettings(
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
        let connector = LiteRtChatCompletion(modelId: modelPath, settings: settings)
        let exec = ExecutionSettings(
            temperature: 0.2,
            maxTokens: 256,
            topP: 0.95,
            stopSequences: [],
            candidateCount: 1,
            tools: [],
            toolChoice: nil)
        let history = Self.buildChatHistory(from: historyLines)
        let result = connector.runCompletion(history: history, settings: exec)
        let trimmed = result.text.trimmingCharacters(in: CharacterSet.whitespacesAndNewlines)
        if trimmed.isEmpty {
            return "(empty response; finishReason=\(result.finishReason))"
        }
        return trimmed
    }

    private static func buildChatHistory(from lines: [(role: String, text: String)]) -> [ChatMessage] {
        var out: [ChatMessage] = []
        out.reserveCapacity(lines.count)
        for line in lines {
            let role: ChatRole =
                line.role == "assistant"
                    ? .assistant : .user
            let part = ContentPart(type: .text, text: line.text, metadata: [:])
            let msg = ChatMessage(
                role: role,
                parts: [part],
                toolResults: [],
                metadata: [:])
            out.append(msg)
        }
        return out
    }
}

#Preview {
    ContentView()
}
