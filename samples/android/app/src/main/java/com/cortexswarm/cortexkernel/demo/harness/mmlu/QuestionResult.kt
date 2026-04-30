package com.cortexswarm.cortexkernel.demo.harness.mmlu

data class QuestionResult(
    val id: String,
    val question: String,
    val expected: String,
    val predicted: String,
    val correct: Boolean
)
