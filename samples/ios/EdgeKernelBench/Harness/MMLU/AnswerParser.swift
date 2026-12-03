import Foundation

enum AnswerParser {
    private static let singleLetter = try! NSRegularExpression(pattern: #"^\s*([A-D])\s*$"#, options: .caseInsensitive)
    private static let answerPhrase = try! NSRegularExpression(pattern: #"Answer:\s*([A-D])"#, options: .caseInsensitive)
    private static let lastLetter   = try! NSRegularExpression(pattern: #"\b([A-D])\b"#, options: .caseInsensitive)

    static func parse(_ response: String) -> String {
        let trimmed = response.trimmingCharacters(in: .whitespacesAndNewlines)
        let range = NSRange(trimmed.startIndex..., in: trimmed)
        if let m = singleLetter.firstMatch(in: trimmed, range: range), let r = Range(m.range(at: 1), in: trimmed) {
            return String(trimmed[r]).uppercased()
        }
        if let m = answerPhrase.firstMatch(in: trimmed, range: range), let r = Range(m.range(at: 1), in: trimmed) {
            return String(trimmed[r]).uppercased()
        }
        let matches = lastLetter.matches(in: trimmed, range: range)
        if let last = matches.last, let r = Range(last.range(at: 1), in: trimmed) {
            return String(trimmed[r]).uppercased()
        }
        return ""
    }
}
