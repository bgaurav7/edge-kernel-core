package com.cortexswarm.cortexkernel.bench.ui

import com.cortexswarm.cortexkernel.bench.harness.BaseTest
import com.cortexswarm.cortexkernel.bench.ui.accuracy.AccuracyTest
import com.cortexswarm.cortexkernel.bench.ui.backend.BackendTest
import com.cortexswarm.cortexkernel.bench.ui.connector.ConnectorTest
import com.cortexswarm.cortexkernel.bench.ui.edgemmeval.EdgeMMEvalTest
import com.cortexswarm.cortexkernel.bench.ui.lifecycle.ModelLifecycleTest
import com.cortexswarm.cortexkernel.bench.ui.perf.PerformanceBenchTest
import com.cortexswarm.cortexkernel.bench.ui.tooluse.ToolUseTest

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
