package com.cortexswarm.cortexkernel.demo.ui

import com.cortexswarm.cortexkernel.demo.harness.BaseTest
import com.cortexswarm.cortexkernel.demo.ui.accuracy.AccuracyTest
import com.cortexswarm.cortexkernel.demo.ui.backend.BackendTest
import com.cortexswarm.cortexkernel.demo.ui.connector.ConnectorTest
import com.cortexswarm.cortexkernel.demo.ui.lifecycle.ModelLifecycleTest
import com.cortexswarm.cortexkernel.demo.ui.perf.PerformanceBenchTest
import com.cortexswarm.cortexkernel.demo.ui.tooluse.ToolUseTest

object TestRegistry {

    private val tests: List<BaseTest> = listOf(
        ModelLifecycleTest(),
        ConnectorTest(),
        BackendTest(),
        ToolUseTest(),
        AccuracyTest(),
        PerformanceBenchTest(),
        // MemoryTest(),      ← added by future epic
    )

    fun all(): List<BaseTest> = tests

    fun find(id: String): BaseTest =
        tests.firstOrNull { it.id == id }
            ?: error("TestRegistry: no test registered with id '$id'")
}
