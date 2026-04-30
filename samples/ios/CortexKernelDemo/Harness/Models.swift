// Models.swift — all data structures for the harness. No logic. No LiteRT-LM imports.

import Foundation
import QuartzCore  // CACurrentMediaTime

// ── Flow definition ──────────────────────────────────────────────────────

struct StepDef: Decodable {
    let step: String
    let params: [String: AnyCodable]?
    // Parsed for JSON compatibility; FlowRunner does not iterate — AnswerMcqStep owns dataset iteration internally.
    let repeatForDataset: Bool

    var paramsMap: [String: Any] { params?.mapValues { $0.value } ?? [:] }

    private enum CodingKeys: String, CodingKey {
        case step, params
        case repeatForDataset = "repeat_for_dataset"
    }

    init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        step             = try c.decode(String.self, forKey: .step)
        params           = try c.decodeIfPresent([String: AnyCodable].self, forKey: .params)
        repeatForDataset = (try? c.decodeIfPresent(Bool.self, forKey: .repeatForDataset)) ?? false
    }
}

struct DatasetConfig: Decodable {
    let source: String
    let split: String
    let maxSamples: Int?

    private enum CodingKeys: String, CodingKey { case source, split, maxSamples }

    init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        source     = try c.decode(String.self, forKey: .source)
        split      = try c.decodeIfPresent(String.self, forKey: .split) ?? "test"
        maxSamples = try c.decodeIfPresent(Int.self, forKey: .maxSamples)
    }
}

struct RepeatConfig: Decodable {
    let iterations: Int
    let warmup: Int

    private enum CodingKeys: String, CodingKey { case iterations, warmup }

    init(from decoder: Decoder) throws {
        let c  = try decoder.container(keyedBy: CodingKeys.self)
        iterations = try c.decode(Int.self, forKey: .iterations)
        warmup     = try c.decodeIfPresent(Int.self, forKey: .warmup) ?? 2
    }
}

struct FlowConfig: Decodable {
    let model: String?
    let maxTokens: Int?
    let backend: String?
}

struct Flow: Decodable {
    let flow: String
    let tag: String
    let config: FlowConfig?
    let steps: [StepDef]?
    let dataset: DatasetConfig?
    let step: String?
    let params: [String: AnyCodable]?
    let `repeat`: RepeatConfig?
    let metrics: [String]?
    let scoring: [String: String]?

    var paramsMap: [String: Any] { params?.mapValues { $0.value } ?? [:] }
}

// ── Execution context ────────────────────────────────────────────────────

final class FlowContext: @unchecked Sendable {
    var config: ResolvedConfig
    var data: [String: Any] = [:]

    init(config: ResolvedConfig) {
        self.config = config
    }
}

struct ResolvedConfig {
    let model: String
    var maxTokens: Int = 1024
    var temperature: Float = 1.0
    var backend: String = "cpu"
}

// ── Step protocol ─────────────────────────────────────────────────────────

protocol FlowStep: Sendable {
    var name: String { get }
    func run(ctx: FlowContext, params: [String: Any]) async -> StepResult
}

// ── Step result ───────────────────────────────────────────────────────────

struct StepResult: @unchecked Sendable {
    let stepName: String
    let stepType: String
    let durationMs: Double
    let passed: Bool
    let error: String?
    let metadata: [String: Any]

    init(stepName: String, stepType: String, durationMs: Double,
         passed: Bool, error: String? = nil, metadata: [String: Any] = [:]) {
        self.stepName   = stepName
        self.stepType   = stepType
        self.durationMs = durationMs
        self.passed     = passed
        self.error      = error
        self.metadata   = metadata
    }
}

// ── Run reports ───────────────────────────────────────────────────────────

struct FlowReport {
    let flowName: String
    let tag: String
    let results: [StepResult]
    let startMs: Double
    let stopMs: Double

    var passed: Bool { results.allSatisfy { $0.passed } }
    var failedStep: StepResult? { results.first { !$0.passed } }
}

struct BenchReport {
    let flowName: String
    let stepType: String
    let tag: String
    let iterations: Int
    let warmup: Int
    let timingsMs: [Double]
    let startMs: Double
    let stopMs: Double

    var minMs: Double    { timingsMs.min() ?? 0 }
    var maxMs: Double    { timingsMs.max() ?? 0 }
    var medianMs: Double { timingsMs.sorted()[timingsMs.count / 2] }
    var p95Ms: Double    { timingsMs.sorted()[max(0, min(timingsMs.count - 1, Int(Double(timingsMs.count) * 0.95)))] }
}
