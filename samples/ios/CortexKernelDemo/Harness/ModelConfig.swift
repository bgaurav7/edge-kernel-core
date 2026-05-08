struct ModelConfig: Sendable {
    let id: String
    let relativePath: String
    let backends: [String]
}

enum ModelCatalog {
    static let gemma4E2b = ModelConfig(
        id:           "gemma-4-e2b",
        relativePath: "litertlm/gemma-4-E2B-it.litertlm",
        backends:     ["cpu", "auto"]
    )
    static let gemma4E4b = ModelConfig(
        id:           "gemma-4-e4b",
        relativePath: "litertlm/gemma-4-E4B-it.litertlm",
        backends:     ["cpu", "auto"]
    )
    static let gemma3nE2b = ModelConfig(
        id:           "gemma-3n-e2b",
        relativePath: "litertlm/gemma-3n-E2B-it.litertlm",
        backends:     ["cpu", "auto"]
    )
    static let gemma3nE4b = ModelConfig(
        id:           "gemma-3n-e4b",
        relativePath: "litertlm/gemma-3n-E4B-it.litertlm",
        backends:     ["cpu", "auto"]
    )
    static let gemma3_1b = ModelConfig(
        id:           "gemma-3-1b",
        relativePath: "litertlm/Gemma3-1B-IT_multi-prefill-seq_q4_ekv4096.litertlm",
        backends:     ["cpu", "auto"]
    )
    static let gemma3_270m = ModelConfig(
        id:           "gemma-3-270m",
        relativePath: "litertlm/gemma3-270m-it-q8.litertlm",
        backends:     ["cpu", "auto"]
    )
    static let functionGemma = ModelConfig(
        id:           "functiongemma",
        relativePath: "litertlm/functiongemma-mobile-actions_q8_ekv1024.litertlm",
        backends:     ["cpu", "auto"]
    )
    static let qwen3_0_6b = ModelConfig(
        id:           "qwen3-0.6b",
        relativePath: "litertlm/Qwen3-0.6B.litertlm",
        backends:     ["cpu", "auto"]
    )
    static let qwen2_5_1_5b = ModelConfig(
        id:           "qwen2.5-1.5b",
        relativePath: "litertlm/Qwen2.5-1.5B-Instruct_multi-prefill-seq_q8_ekv4096.litertlm",
        backends:     ["cpu", "auto"]
    )
    static let deepseekR1_1_5b = ModelConfig(
        id:           "deepseek-r1-1.5b",
        relativePath: "litertlm/DeepSeek-R1-Distill-Qwen-1.5B_multi-prefill-seq_q8_ekv4096.litertlm",
        backends:     ["cpu", "auto"]
    )
    static let phi4Mini = ModelConfig(
        id:           "phi-4-mini",
        relativePath: "litertlm/Phi-4-mini-instruct_multi-prefill-seq_q8_ekv4096.litertlm",
        backends:     ["cpu", "auto"]
    )
    static let fastvlm0_5b = ModelConfig(
        id:           "fastvlm-0.5b",
        relativePath: "litertlm/FastVLM-0.5B.litertlm",
        backends:     ["cpu", "auto"]
    )

    static let all: [ModelConfig] = [
        gemma4E2b, gemma4E4b, gemma3nE2b, gemma3nE4b,
        gemma3_1b, gemma3_270m, functionGemma,
        qwen3_0_6b, qwen2_5_1_5b, deepseekR1_1_5b,
        phi4Mini, fastvlm0_5b,
    ]

    static func find(_ id: String) -> ModelConfig? { all.first { $0.id == id } }
}
