package io.github.bgaurav7.litekernel.bench.harness.mmlu

object McqPromptBuilder {
    fun build(entry: MmluEntry): String {
        val letters = listOf("A", "B", "C", "D")
        val choices = entry.choices.mapIndexed { i, c -> "${letters[i]}. $c" }.joinToString("\n")
        return "${entry.question}\n\n$choices\n\nAnswer with a single letter (A, B, C, or D)."
    }
}
