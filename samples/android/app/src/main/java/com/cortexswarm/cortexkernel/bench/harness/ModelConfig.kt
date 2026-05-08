package com.cortexswarm.cortexkernel.bench.harness

data class ModelConfig(
    val id: String,
    val relativePath: String,
    val backends: List<String>
)

object ModelCatalog {
    val GEMMA_4_E2B = ModelConfig(
        id           = "gemma-4-e2b",
        relativePath = "litertlm/gemma-4-E2B-it.litertlm",
        backends     = listOf("cpu", "auto")
    )
    val GEMMA_4_E4B = ModelConfig(
        id           = "gemma-4-e4b",
        relativePath = "litertlm/gemma-4-E4B-it.litertlm",
        backends     = listOf("cpu", "auto")
    )
    val GEMMA_3N_E2B = ModelConfig(
        id           = "gemma-3n-e2b",
        relativePath = "litertlm/gemma-3n-E2B-it.litertlm",
        backends     = listOf("cpu", "auto")
    )
    val GEMMA_3N_E4B = ModelConfig(
        id           = "gemma-3n-e4b",
        relativePath = "litertlm/gemma-3n-E4B-it.litertlm",
        backends     = listOf("cpu", "auto")
    )
    val GEMMA_3_1B = ModelConfig(
        id           = "gemma-3-1b",
        relativePath = "litertlm/Gemma3-1B-IT_multi-prefill-seq_q4_ekv4096.litertlm",
        backends     = listOf("cpu", "auto")
    )
    val GEMMA_3_270M = ModelConfig(
        id           = "gemma-3-270m",
        relativePath = "litertlm/gemma3-270m-it-q8.litertlm",
        backends     = listOf("cpu", "auto")
    )
    val FUNCTION_GEMMA = ModelConfig(
        id           = "functiongemma",
        relativePath = "litertlm/functiongemma-mobile-actions_q8_ekv1024.litertlm",
        backends     = listOf("cpu", "auto")
    )
    val QWEN3_0_6B = ModelConfig(
        id           = "qwen3-0.6b",
        relativePath = "litertlm/Qwen3-0.6B.litertlm",
        backends     = listOf("cpu", "auto")
    )
    val QWEN2_5_1_5B = ModelConfig(
        id           = "qwen2.5-1.5b",
        relativePath = "litertlm/Qwen2.5-1.5B-Instruct_multi-prefill-seq_q8_ekv4096.litertlm",
        backends     = listOf("cpu", "auto")
    )
    val DEEPSEEK_R1_1_5B = ModelConfig(
        id           = "deepseek-r1-1.5b",
        relativePath = "litertlm/DeepSeek-R1-Distill-Qwen-1.5B_multi-prefill-seq_q8_ekv4096.litertlm",
        backends     = listOf("cpu", "auto")
    )
    val PHI_4_MINI = ModelConfig(
        id           = "phi-4-mini",
        relativePath = "litertlm/Phi-4-mini-instruct_multi-prefill-seq_q8_ekv4096.litertlm",
        backends     = listOf("cpu", "auto")
    )
    val FASTVLM_0_5B = ModelConfig(
        id           = "fastvlm-0.5b",
        relativePath = "litertlm/FastVLM-0.5B.litertlm",
        backends     = listOf("cpu", "auto")
    )

    val all: List<ModelConfig> = listOf(
        GEMMA_4_E2B, GEMMA_4_E4B, GEMMA_3N_E2B, GEMMA_3N_E4B,
        GEMMA_3_1B, GEMMA_3_270M, FUNCTION_GEMMA,
        QWEN3_0_6B, QWEN2_5_1_5B, DEEPSEEK_R1_1_5B,
        PHI_4_MINI, FASTVLM_0_5B
    )

    fun find(id: String): ModelConfig? = all.firstOrNull { it.id == id }
}
