enum McqPromptBuilder {
    static func build(_ entry: MmluEntry) -> String {
        let letters = ["A", "B", "C", "D"]
        let choices = entry.choices.enumerated()
            .map { "\(letters[$0.offset]). \($0.element)" }
            .joined(separator: "\n")
        return "\(entry.question)\n\n\(choices)\n\nAnswer with a single letter (A, B, C, or D)."
    }
}
