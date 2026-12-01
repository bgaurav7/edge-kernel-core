package io.github.bgaurav7.litekernel.bench.harness

import androidx.compose.runtime.Composable

interface BaseTest {
    val id: String
    val name: String
    val description: String
    val tags: List<TestTag>
    val options: List<TestOption>

    suspend fun preflight(
        config: ResolvedConfig,
        onProgress: (PreflightResult) -> Unit
    ): PreflightResult

    @Composable fun ManualScreen(config: ResolvedConfig)

    fun flowFiles(): List<String>

    fun registerSteps() {}
}

enum class TestTag { MANUAL, AUTO, BENCH }

data class TestOption(
    val key: String,
    val label: String,
    val choices: List<String>,
    val default: String
)

sealed class PreflightResult {
    object Idle : PreflightResult()
    data class Checking(val message: String) : PreflightResult()
    object Ready : PreflightResult()
    data class Error(val message: String) : PreflightResult()
}
