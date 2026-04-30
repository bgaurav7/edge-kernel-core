package com.cortexswarm.cortexkernel.demo.harness.tooluse

data class ToolCallData(
    val id: String,
    val name: String,
    val arguments: Map<String, String>
)
