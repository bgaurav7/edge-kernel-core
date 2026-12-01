struct MmluEntry: Decodable {
    let id: String
    let subject: String
    let question: String
    let choices: [String]
    let answer: String
}
