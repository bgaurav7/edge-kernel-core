package com.cortexswarm.cortexkernel.bench.harness

import com.cortexswarm.cortexkernel.bench.ui.home.SampleModelPaths

data class ModelConfig(
    val id: String,
    val relativePath: String,
    val backends: List<String>
)

object ModelCatalog {
    val GEMMA_4_2B = ModelConfig(
        id           = "gemma-4-2b",
        relativePath = SampleModelPaths.LITERTLM_RELATIVE,
        backends     = listOf("cpu", "auto")
    )

    val all: List<ModelConfig> = listOf(GEMMA_4_2B)

    fun find(id: String): ModelConfig? = all.firstOrNull { it.id == id }
}
