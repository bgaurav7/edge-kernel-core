package io.github.bgaurav7.litekernel.bench.ui

import io.github.bgaurav7.litekernel.bench.harness.BaseTest
import io.github.bgaurav7.litekernel.bench.ui.accuracy.AccuracyTest
import io.github.bgaurav7.litekernel.bench.ui.backend.BackendTest
import io.github.bgaurav7.litekernel.bench.ui.connector.ConnectorTest
import io.github.bgaurav7.litekernel.bench.ui.edgemmeval.EdgeMMEvalTest
import io.github.bgaurav7.litekernel.bench.ui.lifecycle.ModelLifecycleTest
import io.github.bgaurav7.litekernel.bench.ui.perf.PerformanceBenchTest
import io.github.bgaurav7.litekernel.bench.ui.tooluse.ToolUseTest

object TestRegistry {

    private val tests: List<BaseTest> = listOf(
        ModelLifecycleTest(),
        ConnectorTest(),
        BackendTest(),
        ToolUseTest(),
        AccuracyTest(),
        PerformanceBenchTest(),
        EdgeMMEvalTest(),
        // MemoryTest(),      ← added by future epic
    )

    fun all(): List<BaseTest> = tests

    fun find(id: String): BaseTest =
        tests.firstOrNull { it.id == id }
            ?: error("TestRegistry: no test registered with id '$id'")
}
