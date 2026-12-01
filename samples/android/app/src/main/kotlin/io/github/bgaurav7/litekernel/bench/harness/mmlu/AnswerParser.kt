package io.github.bgaurav7.litekernel.bench.harness.mmlu

object AnswerParser {
    private val singleLetter = Regex("^\\s*([A-D])\\s*$", RegexOption.IGNORE_CASE)
    private val answerPhrase = Regex("Answer:\\s*([A-D])", RegexOption.IGNORE_CASE)
    private val lastLetter   = Regex("\\b([A-D])\\b", RegexOption.IGNORE_CASE)

    fun parse(response: String): String {
        val trimmed = response.trim()
        singleLetter.find(trimmed)?.let { return it.groupValues[1].uppercase() }
        answerPhrase.find(trimmed)?.let { return it.groupValues[1].uppercase() }
        lastLetter.findAll(trimmed).lastOrNull()?.let { return it.groupValues[1].uppercase() }
        return ""
    }
}
