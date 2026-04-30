package com.cortexswarm.cortexkernel.demo.ui

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import com.cortexswarm.cortexkernel.demo.harness.PreflightResult
import com.cortexswarm.cortexkernel.demo.harness.ResolvedConfig
import com.cortexswarm.cortexkernel.demo.harness.SampleTest
import com.cortexswarm.cortexkernel.demo.harness.TestOption
import com.cortexswarm.cortexkernel.demo.harness.TestTag
import kotlinx.coroutines.delay

class StubTest : SampleTest {
    override val id = "stub"
    override val name = "Stub Test"
    override val description = "Development stub — remove before Epic 3"
    override val tags = listOf(TestTag.MANUAL, TestTag.AUTO, TestTag.BENCH)
    override val options = listOf(
        TestOption("backend", "Backend", listOf("cpu", "gpu"), "cpu")
    )

    override suspend fun preflight(
        config: ResolvedConfig,
        onProgress: (PreflightResult) -> Unit
    ): PreflightResult {
        onProgress(PreflightResult.Checking("Checking stub…"))
        delay(500)
        return PreflightResult.Ready
    }

    @Composable
    override fun ManualScreen(config: ResolvedConfig) {
        Box(contentAlignment = Alignment.Center, modifier = Modifier.fillMaxSize()) {
            Text("Stub manual screen — ${config.model}")
        }
    }

    override fun flowFiles() = listOf("stub_auto.json", "stub_bench.json")
}
