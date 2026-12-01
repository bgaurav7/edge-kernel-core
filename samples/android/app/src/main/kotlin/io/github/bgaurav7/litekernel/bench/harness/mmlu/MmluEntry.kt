package io.github.bgaurav7.litekernel.bench.harness.mmlu

data class MmluEntry(
    val id: String,
    val subject: String,
    val question: String,
    val choices: List<String>,
    val answer: String
)
