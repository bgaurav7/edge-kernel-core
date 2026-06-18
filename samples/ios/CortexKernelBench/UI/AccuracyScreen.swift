// AccuracyScreen.swift — manual test UI for Epic 9 Accuracy Benchmark.

@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import Foundation
import SwiftUI

// MARK: - ViewModel

final class AccuracyViewModel: ObservableObject, @unchecked Sendable {
    @Published var isBusy: Bool = false
    @Published var status: String = ""
    @Published var progress: Double = 0
    @Published var total: Int = 0
    @Published var correct: Int = 0
    @Published var isDone: Bool = false
    @Published var wrongAnswers: [QuestionResult] = []

    func run(config: ResolvedConfig) {
        guard !isBusy else { return }

        Task { @MainActor in
            self.isBusy       = true
            self.status       = "Loading dataset…"
            self.progress     = 0
            self.total        = 0
            self.correct      = 0
            self.isDone       = false
            self.wrongAnswers = []
        }

        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }

            // Load dataset from bundle
            guard let url = Bundle.main.url(
                forResource: "mmlu_subset",
                withExtension: "json",
                subdirectory: "datasets"
            ) else {
                await MainActor.run {
                    self.status = "Error: dataset not found in bundle"
                    self.isBusy = false
                }
                return
            }

            let data: Data
            do {
                data = try Data(contentsOf: url)
            } catch {
                await MainActor.run {
                    self.status = "Error reading dataset: \(error.localizedDescription)"
                    self.isBusy = false
                }
                return
            }

            let entries: [MmluEntry]
            do {
                entries = try JSONDecoder().decode([MmluEntry].self, from: data)
            } catch {
                await MainActor.run {
                    self.status = "Error decoding dataset: \(error.localizedDescription)"
                    self.isBusy = false
                }
                return
            }

            let datasetCount = entries.count
            await MainActor.run {
                self.total  = datasetCount
                self.status = "Loading model…"
            }

            // Build engine
            let rel = config.model == "default"
                ? "litertlm/gemma-4-E2B-it.litertlm"
                : config.model
            let path = ModelPathResolver.resolve(rel)

            guard ModelPathResolver.exists(rel) else {
                await MainActor.run {
                    self.status = "Model not found: \(path)"
                    self.isBusy = false
                }
                return
            }

            let settings = AiSettings(
                modelPath:             path,
                accelerator:           .cpu,
                numThreads:            4,
                enableVision:          false,
                enableAudio:           false,
                visionAccelerator:     .gpu,
                audioAccelerator:      .cpu,
                allowFallback:         true,
                waitTimeoutSeconds:    120,
                maxBatchSize:          1,
                normalizeEmbeddings:   true,
                historyOverflowPolicy: .stop
            )
            let engine = LiteRtLm.makeChatCompletion(modelPath: path, settings: settings) as! LiteRtLmChatCompletion

            let exec = ExecutionSettings(
                temperature:         0.0,
                maxTokens:           32,
                topP:                1.0,
                stopSequences:       [],
                candidateCount:      1,
                tools:               [],
                toolChoice:          nil,
                constrainedDecoding: nil
            )

            await MainActor.run {
                self.status = "Running benchmark…"
            }

            var correctCount = 0
            var wrongs: [QuestionResult] = []

            for (index, entry) in entries.enumerated() {
                let prompt = McqPromptBuilder.build(entry)
                let userPart = ContentPart(type: .text, text: prompt)
                let history: [ChatMessage] = [
                    ChatMessage(role: .user, parts: [userPart], toolResults: [], metadata: [:])
                ]

                let result = engine.runCompletion(history: history, settings: exec)
                let predicted = AnswerParser.parse(result.text.trimmingCharacters(in: .whitespacesAndNewlines))
                let isCorrect = predicted == entry.answer.uppercased()

                if isCorrect { correctCount += 1 }

                let qr = QuestionResult(
                    id:        entry.id,
                    question:  entry.question,
                    expected:  entry.answer.uppercased(),
                    predicted: predicted,
                    correct:   isCorrect
                )
                if !isCorrect { wrongs.append(qr) }

                let currentIndex   = index + 1
                let currentCorrect = correctCount
                let currentWrongs  = wrongs

                await MainActor.run {
                    self.progress     = Double(currentIndex) / Double(datasetCount)
                    self.correct      = currentCorrect
                    self.wrongAnswers = currentWrongs
                    self.status       = "\(currentIndex)/\(datasetCount) — \(currentCorrect) correct"
                }
            }

            let finalAccuracy = datasetCount > 0
                ? String(format: "%.1f%%", Double(correctCount) / Double(datasetCount) * 100)
                : "N/A"

            await MainActor.run {
                self.status   = "Done — accuracy: \(finalAccuracy) (\(correctCount)/\(datasetCount))"
                self.isBusy   = false
                self.isDone   = true
                self.progress = 1.0
            }
        }
    }

    func reset() {
        isBusy       = false
        status       = ""
        progress     = 0
        total        = 0
        correct      = 0
        isDone       = false
        wrongAnswers = []
    }
}

// MARK: - View

struct AccuracyScreen: View {
    @StateObject private var vm = AccuracyViewModel()
    let config: ResolvedConfig

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                Text("MMLU Accuracy Benchmark")
                    .font(.headline)
                    .frame(maxWidth: .infinity, alignment: .leading)

                if vm.isBusy || vm.isDone {
                    ProgressView(value: vm.progress)
                        .progressViewStyle(.linear)
                        .animation(.easeInOut, value: vm.progress)
                }

                HStack(spacing: 8) {
                    if vm.isBusy {
                        ProgressView()
                            .scaleEffect(0.8)
                    }
                    if !vm.status.isEmpty {
                        Text(vm.status)
                            .font(.caption)
                            .foregroundStyle(.secondary)
                            .frame(maxWidth: .infinity, alignment: .leading)
                    }
                }

                HStack(spacing: 12) {
                    Button("Run Benchmark") {
                        vm.run(config: config)
                    }
                    .disabled(vm.isBusy)
                    .buttonStyle(.borderedProminent)

                    if vm.isDone {
                        Button("Reset") {
                            vm.reset()
                        }
                        .buttonStyle(.bordered)
                    }
                }

                if vm.isDone && !vm.wrongAnswers.isEmpty {
                    Divider()

                    Text("Wrong Answers (\(vm.wrongAnswers.count))")
                        .font(.subheadline)
                        .fontWeight(.semibold)

                    LazyVStack(alignment: .leading, spacing: 12) {
                        ForEach(vm.wrongAnswers, id: \.id) { item in
                            WrongAnswerRow(result: item)
                        }
                    }
                }
            }
            .padding()
        }
        .navigationTitle("Accuracy Benchmark")
        .navigationBarTitleDisplayMode(.inline)
    }
}

// MARK: - Wrong Answer Row

private struct WrongAnswerRow: View {
    let result: QuestionResult

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(result.question)
                .font(.caption)
                .foregroundStyle(.primary)

            HStack(spacing: 16) {
                HStack(spacing: 4) {
                    Text("Expected:")
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                    Text(result.expected)
                        .font(.caption)
                        .fontWeight(.semibold)
                        .foregroundStyle(.green)
                }

                HStack(spacing: 4) {
                    Text("Got:")
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                    Text(result.predicted.isEmpty ? "(none)" : result.predicted)
                        .font(.caption)
                        .fontWeight(.semibold)
                        .foregroundStyle(.red)
                }
            }
        }
        .padding(8)
        .background(Color(.secondarySystemGroupedBackground))
        .clipShape(RoundedRectangle(cornerRadius: 6))
    }
}
