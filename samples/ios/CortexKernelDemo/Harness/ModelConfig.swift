struct ModelConfig: Sendable {
    let id: String
    let relativePath: String
    let backends: [String]
}

enum ModelCatalog {
    static let gemma4_2b = ModelConfig(
        id:           "gemma-4-2b",
        relativePath: "litertlm/gemma-4-E2B-it.litertlm",
        backends:     ["cpu", "auto"]
    )

    static let all: [ModelConfig] = [gemma4_2b]

    static func find(_ id: String) -> ModelConfig? { all.first { $0.id == id } }
}
