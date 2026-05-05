// EdgeMMEvalModels.swift — data types for the EdgeMMEval benchmark (no LiteRT-LM imports).

import Foundation

// MARK: - Sample

struct EdgeMMSample: Codable, Sendable {
    let test_id:            String
    let modality:           String
    let file_name:          String?
    let prompt:             String?
    let reference:          String?
    let reference_variants: [String]?
    let tags:               [String]?
    let concern:            String?
    let status:             String
    let task:               String?
    let note:               String?
    let eval_turn:          Int?
    let turns:              [EdgeMMTurn]?
    let tools:              [EdgeMMToolDef]?
    let reference_tool:     String?
    let reference_args:     [String: String]?
    let modalities_used:    [String]?
    let scoring_mode:       String?
    let constraint_type:    String?
    let constraint:         String?
    let input_modality:     String?
    let sample_rate:        Int?
    let duration_s:         Double?

    // tools field decoded but not used (arbitrary JSON array)
    private enum CodingKeys: String, CodingKey {
        case test_id, modality, file_name, prompt, reference, reference_variants,
             tags, concern, status, task, note, eval_turn, turns, tools,
             reference_tool, reference_args, modalities_used, scoring_mode,
             constraint_type, constraint, input_modality, sample_rate, duration_s
    }

    init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        test_id            = try c.decode(String.self, forKey: .test_id)
        modality           = try c.decode(String.self, forKey: .modality)
        file_name          = try c.decodeIfPresent(String.self, forKey: .file_name)
        prompt             = try c.decodeIfPresent(String.self, forKey: .prompt)
        reference          = try c.decodeIfPresent(String.self, forKey: .reference)
        reference_variants = try c.decodeIfPresent([String].self, forKey: .reference_variants)
        tags               = try c.decodeIfPresent([String].self, forKey: .tags)
        concern            = try c.decodeIfPresent(String.self, forKey: .concern)
        status             = (try? c.decodeIfPresent(String.self, forKey: .status)) ?? "ready"
        task               = try c.decodeIfPresent(String.self, forKey: .task)
        note               = try c.decodeIfPresent(String.self, forKey: .note)
        eval_turn          = try c.decodeIfPresent(Int.self, forKey: .eval_turn)
        turns              = try c.decodeIfPresent([EdgeMMTurn].self, forKey: .turns)
        tools              = try c.decodeIfPresent([EdgeMMToolDef].self, forKey: .tools)
        reference_tool     = try c.decodeIfPresent(String.self, forKey: .reference_tool)
        reference_args     = try c.decodeIfPresent([String: String].self, forKey: .reference_args)
        modalities_used    = try c.decodeIfPresent([String].self, forKey: .modalities_used)
        scoring_mode       = try c.decodeIfPresent(String.self, forKey: .scoring_mode)
        constraint_type    = try c.decodeIfPresent(String.self, forKey: .constraint_type)
        constraint         = try c.decodeIfPresent(String.self, forKey: .constraint)
        input_modality     = try c.decodeIfPresent(String.self, forKey: .input_modality)
        sample_rate        = try c.decodeIfPresent(Int.self, forKey: .sample_rate)
        duration_s         = try c.decodeIfPresent(Double.self, forKey: .duration_s)
    }

    func encode(to encoder: Encoder) throws { /* encode not needed */ }

    var allRefs: [String] {
        let variants = (reference_variants ?? []).filter { !$0.trimmingCharacters(in: .whitespaces).isEmpty }
        if !variants.isEmpty { return variants }
        return [reference].compactMap { $0 }.filter { !$0.trimmingCharacters(in: .whitespaces).isEmpty }
    }

    var needsImage: Bool {
        if file_name?.hasPrefix("images/") == true { return true }
        return turns?.contains { $0.media_type == "image" } ?? false
    }

    var needsAudio: Bool {
        if file_name?.hasPrefix("audio/") == true { return true }
        return turns?.contains { $0.media_type == "audio" } ?? false
    }
}

// MARK: - Tool definition (from dataset)
// Dataset format: {"type":"function","function":{"name":...,"description":...,"parameters":...}}

struct EdgeMMToolDef: Codable, Sendable {
    let type:     String?
    let function: EdgeMMToolFunction?
}

struct EdgeMMToolFunction: Codable, Sendable {
    let name:        String?
    let description: String?
    let parameters:  EdgeMMToolParams?
}

struct EdgeMMToolParams: Codable, Sendable {
    let properties: [String: EdgeMMToolProp]?
    let required:   [String]?
}

struct EdgeMMToolProp: Codable, Sendable {
    let type:        String?
    let description: String?
    let enumValues:  [String]?
    private enum CodingKeys: String, CodingKey {
        case type, description
        case enumValues = "enum"
    }
}

// MARK: - Turn

struct EdgeMMTurn: Codable, Sendable {
    let turn:         Int
    let role:         String
    let content:      String?
    let media_type:   String?
    let media:        String?
    let tool_call_id: String?
}

// MARK: - Result / Stats

struct EdgeMMResult: Sendable {
    let sample:     EdgeMMSample
    let output:     String
    let score:      Double
    let passed:     Bool
    let metric:     String
    let durationMs: Double
    let skipped:    Bool
    let skipReason: String?
}

struct EdgeMMModalityStats: Sendable {
    let modality: String
    let total:    Int
    let passed:   Int
    let skipped:  Int
    let avgScore: Double

    var passRate: Double {
        let scored = total - skipped
        return scored > 0 ? Double(passed) / Double(scored) : 0.0
    }
}
