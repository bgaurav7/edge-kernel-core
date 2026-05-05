package com.cortexswarm.cortexkernel.bench.ui.edgemmeval

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable

@Serializable
data class EdgeMMSample(
    val test_id:            String,
    val modality:           String,
    val file_name:          String?              = null,
    val prompt:             String?              = null,
    val reference:          String?              = null,
    val reference_variants: List<String>?        = null,
    val tags:               List<String>?        = null,
    val concern:            String?              = null,
    val status:             String               = "ready",
    val task:               String?              = null,
    val note:               String?              = null,
    val eval_turn:          Int?                 = null,
    val turns:              List<EdgeMMTurn>?    = null,
    val tools:              List<EdgeMMToolDef>? = null,
    val reference_tool:     String?              = null,
    val reference_args:     Map<String, String>? = null,
    val modalities_used:    List<String>?        = null,
    val scoring_mode:       String?              = null,
    val constraint_type:    String?              = null,
    val constraint:         String?              = null,
    val input_modality:     String?              = null,
    val sample_rate:        Int?                 = null,
    val duration_s:         Double?              = null,
) {
    val allRefs: List<String> get() =
        reference_variants?.filter { it.isNotBlank() }
            ?.takeIf { it.isNotEmpty() }
            ?: listOfNotNull(reference?.takeIf { it.isNotBlank() })

    val needsImage: Boolean get() = when {
        file_name?.startsWith("images/") == true           -> true
        turns?.any { it.media_type == "image" } == true   -> true
        else                                               -> false
    }

    val needsAudio: Boolean get() = when {
        file_name?.startsWith("audio/") == true            -> true
        turns?.any { it.media_type == "audio" } == true   -> true
        else                                               -> false
    }
}

// Dataset format: {"type":"function","function":{"name":...,"description":...,"parameters":...}}
@Serializable
data class EdgeMMToolDef(
    val type: String?          = null,
    @SerialName("function") val fn: EdgeMMToolFunction? = null,
)

@Serializable
data class EdgeMMToolFunction(
    val name:        String?           = null,
    val description: String?           = null,
    val parameters:  EdgeMMToolParams? = null,
)

@Serializable
data class EdgeMMToolParams(
    val properties: Map<String, EdgeMMToolProp>? = null,
    val required:   List<String>?                = null,
)

@Serializable
data class EdgeMMToolProp(
    val type:        String?       = null,
    val description: String?       = null,
    @SerialName("enum") val enumValues: List<String>? = null,
)

@Serializable
data class EdgeMMTurn(
    val turn:         Int,
    val role:         String,
    val content:      String?      = null,
    val media_type:   String?      = null,
    val media:        String?      = null,
    val tool_call_id: String?      = null,
)

data class EdgeMMResult(
    val sample:     EdgeMMSample,
    val output:     String,
    val score:      Double,
    val passed:     Boolean,
    val metric:     String,
    val durationMs: Double,
    val skipped:    Boolean = false,
    val skipReason: String? = null,
)

data class EdgeMMModalityStats(
    val modality: String,
    val total:    Int,
    val passed:   Int,
    val skipped:  Int,
    val avgScore: Double,
) {
    val passRate: Double get() =
        if (total - skipped > 0) passed.toDouble() / (total - skipped) else 0.0
}
