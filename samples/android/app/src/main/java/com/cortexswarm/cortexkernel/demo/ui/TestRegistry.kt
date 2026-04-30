package com.cortexswarm.cortexkernel.demo.ui

import com.cortexswarm.cortexkernel.demo.harness.SampleTest
import com.cortexswarm.cortexkernel.demo.ui.backend.BackendTest
import com.cortexswarm.cortexkernel.demo.ui.connector.ConnectorTest
import com.cortexswarm.cortexkernel.demo.ui.lifecycle.ModelLifecycleTest

object TestRegistry {

    private val tests: List<SampleTest> = listOf(
        ModelLifecycleTest(),
        ConnectorTest(),
        BackendTest(),
        // MemoryTest(),      ← added by future epic
    )

    fun all(): List<SampleTest> = tests

    fun find(id: String): SampleTest =
        tests.firstOrNull { it.id == id }
            ?: error("TestRegistry: no test registered with id '$id'")
}
