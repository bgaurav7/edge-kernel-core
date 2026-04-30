package com.cortexswarm.cortexkernel.demo.ui

import com.cortexswarm.cortexkernel.demo.harness.SampleTest

object TestRegistry {

    private val tests: List<SampleTest> = listOf(
        // ConnectorTest(),   ← added by Epic 4
        // MemoryTest(),      ← added by future epic
    )

    fun all(): List<SampleTest> = tests

    fun find(id: String): SampleTest =
        tests.firstOrNull { it.id == id }
            ?: error("TestRegistry: no test registered with id '$id'")
}
