package io.github.bgaurav7.litekernel.bench.harness

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.*

@Serializable
data class StepDef(
    val step: String,
    val params: JsonObject? = null,
    @SerialName("repeat_for_dataset") val repeatForDataset: Boolean = false
) {
    val paramsMap: Map<String, Any> get() = params?.toAnyMap() ?: emptyMap()
}

@Serializable
data class DatasetConfig(
    val source: String,
    val split: String = "test",
    @SerialName("maxSamples") val maxSamples: Int? = null
)

@Serializable
data class RepeatConfig(
    val iterations: Int,
    val warmup: Int = 2
)

@Serializable
data class FlowConfig(
    val model: String? = null,
    val maxTokens: Int? = null,
    val backend: String? = null
)

@Serializable
data class Flow(
    val flow: String,
    val tag: String,
    val config: FlowConfig? = null,
    val steps: List<StepDef>? = null,
    val dataset: DatasetConfig? = null,
    val step: String? = null,
    val params: JsonObject? = null,
    val repeat: RepeatConfig? = null,
    val metrics: List<String>? = null,
    val scoring: Map<String, String>? = null
) {
    val paramsMap: Map<String, Any> get() = params?.toAnyMap() ?: emptyMap()
}

class FlowContext(var config: ResolvedConfig) {
    val data: MutableMap<String, Any> = mutableMapOf()
}

data class ResolvedConfig(
    val model: String,
    val maxTokens: Int = 1024,
    val temperature: Float = 1.0f,
    val backend: String = "cpu"
)

interface FlowStep {
    val name: String
    suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult
}

data class StepResult(
    val stepName: String,
    val stepType: String,
    val durationMs: Double,
    val passed: Boolean,
    val error: String? = null,
    val metadata: Map<String, Any> = emptyMap()
)

data class FlowReport(
    val flowName: String,
    val tag: String,
    val results: List<StepResult>,
    val startMs: Double,
    val stopMs: Double
) {
    val passed: Boolean get() = results.all { it.passed }
    val failedStep: StepResult? get() = results.firstOrNull { !it.passed }
}

data class BenchReport(
    val flowName: String,
    val stepType: String,
    val tag: String,
    val iterations: Int,
    val warmup: Int,
    val timingsMs: List<Double>,
    val startMs: Double,
    val stopMs: Double
) {
    val minMs: Double get() = timingsMs.minOrNull() ?: 0.0
    val maxMs: Double get() = timingsMs.maxOrNull() ?: 0.0
    val medianMs: Double get() = timingsMs.sorted().let { it[it.size / 2] }
    val p95Ms: Double get() = timingsMs.sorted().let {
        it[maxOf(0, minOf(it.size - 1, (it.size * 0.95).toInt()))]
    }
}

fun JsonObject.toAnyMap(): Map<String, Any> = entries.associate { (k, v) -> k to v.toAny() }

private fun JsonElement.toAny(): Any = when (this) {
    is JsonNull      -> "null"
    is JsonPrimitive -> when {
        isString             -> content
        booleanOrNull != null -> booleanOrNull!!
        intOrNull != null     -> intOrNull!!
        doubleOrNull != null  -> doubleOrNull!!
        else                  -> content
    }
    is JsonArray  -> map { it.toAny() }
    is JsonObject -> toAnyMap()
}
