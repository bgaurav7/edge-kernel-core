// PerfBenchScreen.swift — manual test UI for Epic 10 Performance Benchmark.

@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import Darwin
import Foundation
import QuartzCore
import SwiftUI

// MARK: - ViewModel

final class PerfBenchViewModel: ObservableObject, @unchecked Sendable {
    @Published var isBusy        = false
    @Published var status        = ""
    @Published var iterations: [BenchIterationResult] = []
    @Published var summary: PerfSummary? = nil

    var selectedIterations = 10
    var selectedWarmup     = 2
    var selectedPrompt     = "short"

    struct PerfSummary {
        let ttftMed: Double
        let ttftP95: Double
        let totalMed: Double
        let totalP95: Double
        let tokensPerSec: Double
        let memDeltaMax: Double
        let memStable: Bool
    }

    func run(config: ResolvedConfig) {
        guard !isBusy else { return }

        Task { @MainActor in
            self.isBusy      = true
            self.status      = "Loading model…"
            self.iterations  = []
            self.summary     = nil
        }

        let iters  = selectedIterations
        let warmup = selectedWarmup
        let prompt = selectedPrompt == "long" ? BenchPrompts.long : BenchPrompts.short

        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }

            let rel  = config.model == "default" ? "litertlm/gemma-4-E2B-it.litertlm" : config.model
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
                temperature:         Float(1.0),
                maxTokens:           Int32(512),
                topP:                1.0,
                stopSequences:       [],
                candidateCount:      1,
                tools:               [],
                toolChoice:          nil,
                constrainedDecoding: nil
            )

            let userPart = ContentPart(type: .text, text: prompt)

            await MainActor.run { self.status = "Warming up (\(warmup) runs)…" }

            // Warmup phase
            for w in 1 ... max(1, warmup) {
                let snapshot: [ChatMessage] = [
                    ChatMessage(role: .user, parts: [userPart], toolResults: [], metadata: [:])
                ]
                var tokenCount   = 0
                var firstChunkMs = -1.0
                let iterT0       = CACurrentMediaTime()

                _ = try? await runStreamingAsync(engine: engine, history: snapshot, settings: exec) { _ in
                    let nowMs = (CACurrentMediaTime() - iterT0) * 1_000
                    if firstChunkMs < 0 { firstChunkMs = nowMs }
                    tokenCount += 1
                }

                let totalMs  = (CACurrentMediaTime() - iterT0) * 1_000
                let ttft     = firstChunkMs >= 0 ? firstChunkMs : totalMs
                let row      = BenchIterationResult(
                    id:           -(w),
                    isWarmup:     true,
                    ttftMs:       ttft,
                    totalMs:      totalMs,
                    tokenCount:   tokenCount,
                    memDeltaMb:   0
                )
                await MainActor.run {
                    self.iterations.append(row)
                    self.status = "Warmup \(w)/\(warmup)…"
                }
            }

            await MainActor.run { self.status = "Benchmarking (\(iters) iterations)…" }

            let acc = BenchAccumulator(iterations: iters, warmup: warmup)

            // Measured phase
            for i in 1 ... max(1, iters) {
                let snapshot: [ChatMessage] = [
                    ChatMessage(role: .user, parts: [userPart], toolResults: [], metadata: [:])
                ]
                var firstChunkMs = -1.0
                var tokenCount   = 0
                let memBefore    = self.physicalMemoryMb()
                let iterT0       = CACurrentMediaTime()

                _ = try? await runStreamingAsync(engine: engine, history: snapshot, settings: exec) { _ in
                    let nowMs = (CACurrentMediaTime() - iterT0) * 1_000
                    if firstChunkMs < 0 { firstChunkMs = nowMs }
                    tokenCount += 1
                }

                let totalMs  = (CACurrentMediaTime() - iterT0) * 1_000
                let memAfter = self.physicalMemoryMb()
                let memDelta = max(0, memAfter - memBefore)
                let ttft     = firstChunkMs >= 0 ? firstChunkMs : totalMs

                acc.record(ttft: ttft, total: totalMs, tokens: tokenCount, memDelta: memDelta)

                let row = BenchIterationResult(
                    id:         i,
                    isWarmup:   false,
                    ttftMs:     ttft,
                    totalMs:    totalMs,
                    tokenCount: tokenCount,
                    memDeltaMb: memDelta
                )
                await MainActor.run {
                    self.iterations.append(row)
                    self.status = "Iteration \(i)/\(iters)"
                }
            }

            let ttft  = acc.ttftStats()
            let total = acc.totalStats()
            let sum   = PerfSummary(
                ttftMed:      ttft.median,
                ttftP95:      ttft.p95,
                totalMed:     total.median,
                totalP95:     total.p95,
                tokensPerSec: acc.tokensPerSecMedian(),
                memDeltaMax:  acc.memDeltaMax(),
                memStable:    acc.memIsStable()
            )
            await MainActor.run {
                self.summary = sum
                self.status  = "Done"
                self.isBusy  = false
            }
        }
    }

    func reset() {
        isBusy     = false
        status     = ""
        iterations = []
        summary    = nil
    }

    private func physicalMemoryMb() -> Double {
        var info  = task_vm_info_data_t()
        var count = mach_msg_type_number_t(
            MemoryLayout<task_vm_info_data_t>.size / MemoryLayout<integer_t>.size
        )
        let kr = withUnsafeMutablePointer(to: &info) {
            $0.withMemoryRebound(to: integer_t.self, capacity: Int(count)) {
                task_info(mach_task_self_, task_flavor_t(TASK_VM_INFO), $0, &count)
            }
        }
        return kr == KERN_SUCCESS ? Double(info.phys_footprint) / 1_048_576 : 0
    }
}

// MARK: - View

struct PerfBenchScreen: View {
    @StateObject private var vm = PerfBenchViewModel()
    let config: ResolvedConfig

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                Text("Performance Benchmark")
                    .font(.headline)
                    .frame(maxWidth: .infinity, alignment: .leading)

                configSection

                HStack(spacing: 12) {
                    Button("Run Benchmark") { vm.run(config: config) }
                        .disabled(vm.isBusy)
                        .buttonStyle(.borderedProminent)

                    if vm.summary != nil {
                        Button("Reset") { vm.reset() }
                            .buttonStyle(.bordered)
                    }
                }

                if vm.isBusy || !vm.status.isEmpty {
                    HStack(spacing: 8) {
                        if vm.isBusy { ProgressView().scaleEffect(0.8) }
                        Text(vm.status)
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                }

                if let s = vm.summary { summaryCard(s) }

                if !vm.iterations.isEmpty { iterationTable }
            }
            .padding()
        }
        .navigationTitle("Perf Benchmark")
        .navigationBarTitleDisplayMode(.inline)
    }

    // MARK: - Config chips

    private var configSection: some View {
        VStack(alignment: .leading, spacing: 8) {
            iterChips
            warmupChips
            promptChips
        }
    }

    private var iterChips: some View {
        HStack(spacing: 6) {
            Text("Iterations:").font(.caption).foregroundStyle(.secondary)
            ForEach([5, 10, 20], id: \.self) { n in
                chip("\(n)", selected: vm.selectedIterations == n) {
                    vm.selectedIterations = n
                }
            }
        }
    }

    private var warmupChips: some View {
        HStack(spacing: 6) {
            Text("Warmup:").font(.caption).foregroundStyle(.secondary)
            ForEach([1, 2, 3], id: \.self) { n in
                chip("\(n)", selected: vm.selectedWarmup == n) {
                    vm.selectedWarmup = n
                }
            }
        }
    }

    private var promptChips: some View {
        HStack(spacing: 6) {
            Text("Prompt:").font(.caption).foregroundStyle(.secondary)
            chip("Short", selected: vm.selectedPrompt == "short") { vm.selectedPrompt = "short" }
            chip("Long",  selected: vm.selectedPrompt == "long")  { vm.selectedPrompt = "long"  }
        }
    }

    @ViewBuilder
    private func chip(_ label: String, selected: Bool, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Text(label)
                .font(.caption)
                .padding(.horizontal, 10)
                .padding(.vertical, 4)
                .background(selected ? Color.accentColor : Color(.secondarySystemGroupedBackground))
                .foregroundStyle(selected ? .white : .primary)
                .clipShape(Capsule())
        }
        .buttonStyle(.plain)
        .disabled(vm.isBusy)
    }

    // MARK: - Summary card

    @ViewBuilder
    private func summaryCard(_ s: PerfBenchViewModel.PerfSummary) -> some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("Summary").font(.subheadline).fontWeight(.semibold)

            LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible())], spacing: 10) {
                StatTile(label: "TTFT Median",   value: String(format: "%.0f ms", s.ttftMed))
                StatTile(label: "TTFT P95",      value: String(format: "%.0f ms", s.ttftP95))
                StatTile(label: "Total Median",  value: String(format: "%.0f ms", s.totalMed))
                StatTile(label: "Total P95",     value: String(format: "%.0f ms", s.totalP95))
                StatTile(label: "Tok/s (median)",value: String(format: "%.1f",    s.tokensPerSec))
                StatTile(
                    label: "Mem Δ Max",
                    value: String(format: "%.1f MB", s.memDeltaMax),
                    accent: s.memStable ? .green : .orange
                )
            }
        }
        .padding(12)
        .background(Color(.secondarySystemGroupedBackground))
        .clipShape(RoundedRectangle(cornerRadius: 10))
    }

    // MARK: - Iteration table

    private var iterationTable: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text("Iterations").font(.subheadline).fontWeight(.semibold)

            tableHeader

            ForEach(vm.iterations) { row in
                tableRow(row)
            }
        }
    }

    private var tableHeader: some View {
        HStack {
            Text("#").frame(width: 28, alignment: .leading)
            Text("TTFT").frame(maxWidth: .infinity, alignment: .trailing)
            Text("Total").frame(maxWidth: .infinity, alignment: .trailing)
            Text("Tok").frame(maxWidth: .infinity, alignment: .trailing)
            Text("Tok/s").frame(maxWidth: .infinity, alignment: .trailing)
            Text("Mem Δ").frame(maxWidth: .infinity, alignment: .trailing)
        }
        .font(.system(size: 10, weight: .semibold))
        .foregroundStyle(.secondary)
        .padding(.horizontal, 4)
    }

    @ViewBuilder
    private func tableRow(_ row: BenchIterationResult) -> some View {
        HStack {
            Text(row.isWarmup ? "W\(-row.id)" : "\(row.id)")
                .frame(width: 28, alignment: .leading)
            Text(String(format: "%.0fms", row.ttftMs))
                .frame(maxWidth: .infinity, alignment: .trailing)
            Text(String(format: "%.0fms", row.totalMs))
                .frame(maxWidth: .infinity, alignment: .trailing)
            Text("\(row.tokenCount)")
                .frame(maxWidth: .infinity, alignment: .trailing)
            Text(String(format: "%.1f", row.tokensPerSec))
                .frame(maxWidth: .infinity, alignment: .trailing)
            Text(String(format: "%.1fMB", row.memDeltaMb))
                .frame(maxWidth: .infinity, alignment: .trailing)
        }
        .font(.system(size: 11, design: .monospaced))
        .opacity(row.isWarmup ? 0.4 : 1.0)
        .padding(.horizontal, 4)
        .padding(.vertical, 2)
        .background(row.isWarmup ? Color.clear : Color(.systemBackground))
        .clipShape(RoundedRectangle(cornerRadius: 4))
    }
}

// MARK: - StatTile

private struct StatTile: View {
    let label: String
    let value: String
    var accent: Color = .accentColor

    var body: some View {
        VStack(spacing: 2) {
            Text(label)
                .font(.system(size: 10))
                .foregroundStyle(.secondary)
                .frame(maxWidth: .infinity, alignment: .leading)
            Text(value)
                .font(.system(.body, design: .monospaced).weight(.semibold))
                .foregroundStyle(accent)
                .frame(maxWidth: .infinity, alignment: .leading)
        }
        .padding(8)
        .background(Color(.systemBackground))
        .clipShape(RoundedRectangle(cornerRadius: 6))
    }
}
