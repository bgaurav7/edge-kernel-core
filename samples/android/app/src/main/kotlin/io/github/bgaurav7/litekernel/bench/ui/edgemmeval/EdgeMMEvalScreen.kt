package io.github.bgaurav7.litekernel.bench.ui.edgemmeval

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.BorderStroke
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import io.github.bgaurav7.litekernel.bench.media.MediaContentParts
import io.github.bgaurav7.litekernel.core.ai.litertlm.LiteRtLmChatCompletion
import io.github.bgaurav7.litekernel.core.ai.ChatMessage
import io.github.bgaurav7.litekernel.core.ai.ChatRole
import io.github.bgaurav7.litekernel.core.ai.ContentPart
import io.github.bgaurav7.litekernel.core.ai.ContentPartType
import io.github.bgaurav7.litekernel.core.ai.ExecutionSettings
import io.github.bgaurav7.litekernel.core.ai.JsonKeys
import io.github.bgaurav7.litekernel.core.ai.MetadataKeys
import io.github.bgaurav7.litekernel.core.ai.MetadataValues
import io.github.bgaurav7.litekernel.core.ai.FinishReason
import io.github.bgaurav7.litekernel.core.ai.ToolDefinition
import io.github.bgaurav7.litekernel.core.ai.ToolParameter
import io.github.bgaurav7.litekernel.core.ai.ToolParameterType
import io.github.bgaurav7.litekernel.bench.harness.AppContextHolder
import io.github.bgaurav7.litekernel.bench.harness.AppSettings
import io.github.bgaurav7.litekernel.bench.harness.DeviceInfo
import io.github.bgaurav7.litekernel.bench.harness.ReportStore
import org.json.JSONArray
import org.json.JSONObject
import io.github.bgaurav7.litekernel.bench.harness.EngineHolder
import io.github.bgaurav7.litekernel.bench.harness.ModelPathResolver
import io.github.bgaurav7.litekernel.bench.harness.ResolvedConfig
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import kotlinx.serialization.json.Json

private val MODALITY_ORDER = listOf(
    "text", "structured_output", "tool_call",
    "image", "audio", "multiturn", "combination"
)

@Composable
fun EdgeMMEvalScreen(config: ResolvedConfig) {
    val scope      = rememberCoroutineScope()
    val app        = AppContextHolder.app
    val scrollState = rememberScrollState()

    var isRunning  by remember { mutableStateOf(false) }
    var progress   by remember { mutableIntStateOf(0) }
    var total      by remember { mutableIntStateOf(0) }
    var status     by remember { mutableStateOf("Press Run to start.") }
    var errorMsg   by remember { mutableStateOf<String?>(null) }

    val results    = remember { mutableStateListOf<EdgeMMResult>() }
    val statsMap   = remember { mutableStateOf(mapOf<String, EdgeMMModalityStats>()) }

    var selectedModality by remember { mutableStateOf("all (200)") }
    val modalityChoices = listOf(
        "all (200)", "text (39)", "image (34)", "audio (33)",
        "multiturn (24)", "combination (28)", "structured_output (30)", "tool_call (12)"
    )

    fun buildStats(current: List<EdgeMMResult>): Map<String, EdgeMMModalityStats> =
        current.groupBy { it.sample.modality }.mapValues { (mod, rs) ->
            buildScreenModalityStats(mod, rs)
        }

    fun runBenchmark() {
        isRunning = true
        errorMsg  = null
        results.clear()
        progress  = 0
        status    = "Loading dataset…"

        scope.launch(Dispatchers.IO) {
            val startMs = System.currentTimeMillis().toDouble()
            // --- Load dataset ---
            val jsonFmt = Json { ignoreUnknownKeys = true }
            val rawText: String = try {
                app.assets.open("datasets/edgemmeval/metadata.jsonl").bufferedReader().readText()
            } catch (e: Exception) {
                withContext(Dispatchers.Main) {
                    errorMsg  = "Dataset not found: datasets/edgemmeval/metadata.jsonl"
                    isRunning = false
                }
                return@launch
            }
            val allEntries: List<EdgeMMSample> = try {
                rawText.lines().filter { it.isNotBlank() }
                    .map { jsonFmt.decodeFromString<EdgeMMSample>(it) }
            } catch (e: Exception) {
                withContext(Dispatchers.Main) {
                    errorMsg  = "Failed to parse dataset: ${e.message}"
                    isRunning = false
                }
                return@launch
            }

            val modFilter = selectedModality
                .split(" (").first()
                .replace(" ", "_")
                .let { if (it == "all") emptyList<String>() else listOf(it) }

            val entries = if (modFilter.isEmpty()) allEntries
                          else allEntries.filter { it.modality in modFilter }

            withContext(Dispatchers.Main) {
                total  = entries.size
                status = "Loaded ${entries.size} samples. Loading model…"
            }

            // --- Load engine ---
            val relativePath = config.model.takeIf { it != "default" }
                ?: "litertlm/gemma-4-E2B-it.litertlm"
            val modelPath    = ModelPathResolver.resolve(app, relativePath)
            val engine: LiteRtLmChatCompletion = try {
                EngineHolder.load(modelPath, config.backend)
            } catch (e: Exception) {
                withContext(Dispatchers.Main) {
                    errorMsg  = "Failed to load model: ${e.message}"
                    isRunning = false
                }
                return@launch
            }

            val exec = ExecutionSettings(0.0f, 512, 1.0f, emptyList(), 1, emptyList())
            val modelAttrs = withContext(Dispatchers.IO) { engine.fetchModelInfo().attributes }
            val visionAvailable =
                modelAttrs[MetadataKeys.VISION_AVAILABLE] == MetadataValues.VALUE_TRUE
            val audioAvailable =
                modelAttrs[MetadataKeys.AUDIO_AVAILABLE] == MetadataValues.VALUE_TRUE

            // --- Run samples ---
            for ((idx, sample) in entries.withIndex()) {
                withContext(Dispatchers.Main) {
                    status = "[${idx + 1}/${entries.size}] ${sample.test_id} · ${sample.modality}"
                }

                val t0         = System.currentTimeMillis()
                var output     = ""
                var skipped    = false
                var skipReason: String? = null

                when {
                    sample.needsImage && !visionAvailable -> { skipped = true; skipReason = "vision_not_supported" }
                    sample.needsAudio && !audioAvailable  -> { skipped = true; skipReason = "audio_not_supported" }
                }

                var inferOut = ScreenInferOut("")
                if (!skipped) {
                    inferOut = try {
                        when (sample.modality) {
                            "text"              -> inferText(sample, engine, exec)
                            "structured_output" -> inferStructured(sample, engine, exec)
                            "tool_call"         -> inferToolCall(sample, engine)
                            "multiturn"         -> inferMultiTurn(sample, engine, exec, modelPath)
                            "combination"       -> inferMultiTurn(sample, engine, exec, modelPath)
                            "image"             -> inferImage(sample, modelPath)
                            "audio"             -> inferAudio(sample, modelPath)
                            else               -> inferText(sample, engine, exec)
                        }
                    } catch (e: Exception) {
                        ScreenInferOut("__ERROR__: ${e.message}")
                    }
                    output = inferOut.text
                    if (output.startsWith("__SKIP_")) {
                        skipped    = true
                        skipReason = output.removePrefix("__SKIP_")
                        output     = ""
                    }
                }

                val durationMs = (System.currentTimeMillis() - t0).toDouble()
                val (score, passed, metric) =
                    if (skipped) Triple(0.0, false, "skipped")
                    else EdgeMMEvalScorer.score(sample, output)

                val result = EdgeMMResult(
                    sample           = sample,
                    output           = output,
                    score            = score,
                    passed           = passed,
                    metric           = metric,
                    durationMs       = durationMs,
                    skipped          = skipped,
                    skipReason       = skipReason,
                    promptTokens     = if (skipped) 0 else inferOut.promptTok,
                    completionTokens = if (skipped) 0 else inferOut.completionTok,
                )

                withContext(Dispatchers.Main) {
                    results.add(result)
                    progress        = idx + 1
                    statsMap.value  = buildStats(results)
                }
            }

            val scored  = results.count { !it.skipped }
            val correct = results.count { it.passed && !it.skipped }
            val pct     = if (scored > 0) correct * 100 / scored else 0

            val stopMs = System.currentTimeMillis().toDouble()
            writeEdgeMMCtrf(results.toList(), config, startMs, stopMs, app,
                AppSettings(app).timestampedReports)

            withContext(Dispatchers.Main) {
                status    = "Done · $pct% pass rate ($correct/$scored)"
                isRunning = false
            }
        }
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(16.dp)
            .verticalScroll(scrollState),
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        Text("EdgeMMEval — $selectedModality", style = MaterialTheme.typography.titleMedium)
        Text(
            "${config.model} · ${config.backend.uppercase()}",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )

        HorizontalDivider()

        // Modality picker
        if (!isRunning) {
            Text("Modality", style = MaterialTheme.typography.labelMedium, fontWeight = FontWeight.Medium)
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(6.dp),
            ) {
                listOf("all (200)", "text (39)", "structured_output (30)", "tool_call (12)").forEach { choice ->
                    val active = selectedModality == choice
                    OutlinedButton(
                        onClick  = { selectedModality = choice },
                        border   = BorderStroke(
                            1.dp,
                            if (active) MaterialTheme.colorScheme.primary
                            else MaterialTheme.colorScheme.outline
                        ),
                        colors   = ButtonDefaults.outlinedButtonColors(
                            containerColor = if (active) MaterialTheme.colorScheme.primaryContainer
                                             else MaterialTheme.colorScheme.surface
                        ),
                        modifier = Modifier.weight(1f),
                    ) {
                        Text(
                            choice.split(" (").first().replace("_", " "),
                            style    = MaterialTheme.typography.labelSmall,
                            maxLines = 1,
                        )
                    }
                }
            }
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(6.dp),
            ) {
                listOf("image (34)", "audio (33)", "multiturn (24)", "combination (28)").forEach { choice ->
                    val active = selectedModality == choice
                    OutlinedButton(
                        onClick  = { selectedModality = choice },
                        border   = BorderStroke(
                            1.dp,
                            if (active) MaterialTheme.colorScheme.primary
                            else MaterialTheme.colorScheme.outline
                        ),
                        colors   = ButtonDefaults.outlinedButtonColors(
                            containerColor = if (active) MaterialTheme.colorScheme.primaryContainer
                                             else MaterialTheme.colorScheme.surface
                        ),
                        modifier = Modifier.weight(1f),
                    ) {
                        Text(
                            choice.split(" (").first(),
                            style    = MaterialTheme.typography.labelSmall,
                            maxLines = 1,
                        )
                    }
                }
            }
        }

        // Progress
        if (total > 0) {
            val frac = progress.toFloat() / total.toFloat()
            LinearProgressIndicator(progress = { frac }, modifier = Modifier.fillMaxWidth())

            val scored  = results.count { !it.skipped }
            val correct = results.count { it.passed && !it.skipped }
            val pct     = if (scored > 0) correct * 100 / scored else 0
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
            ) {
                Text("$progress / $total", style = MaterialTheme.typography.bodySmall)
                Text(
                    "$pct% overall",
                    style = MaterialTheme.typography.bodySmall,
                    color = passRateColor(pct),
                )
            }
        }

        // Per-modality bars
        val stats = statsMap.value
        if (stats.isNotEmpty()) {
            Text("By modality", style = MaterialTheme.typography.labelMedium, fontWeight = FontWeight.Medium)
            MODALITY_ORDER.filter { it in stats }.forEach { mod ->
                stats[mod]?.let { ModalityRow(mod, it) }
            }
        }

        // Status / error
        Text(status, style = MaterialTheme.typography.bodySmall,
             color = MaterialTheme.colorScheme.onSurfaceVariant)
        errorMsg?.let {
            Text(it, style = MaterialTheme.typography.bodySmall,
                 color = MaterialTheme.colorScheme.error)
        }

        // Skipped note
        val skippedList = results.filter { it.skipped }
        if (skippedList.isNotEmpty()) {
            val visionSkipped = skippedList.count { it.skipReason == "vision_not_supported" }
            val audioSkipped  = skippedList.count { it.skipReason == "audio_not_supported" }
            Text(
                "${skippedList.size} skipped — $visionSkipped vision, $audioSkipped audio",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }

        HorizontalDivider()

        // Run button
        Button(
            onClick  = { runBenchmark() },
            enabled  = !isRunning,
            modifier = Modifier.fillMaxWidth(),
        ) {
            if (isRunning) {
                CircularProgressIndicator(modifier = Modifier.size(16.dp), strokeWidth = 2.dp)
                Spacer(Modifier.width(8.dp))
                Text("Running $progress / $total…")
            } else {
                Text("Run $selectedModality")
            }
        }

        // Failed samples
        val failed = results.filter { !it.passed && !it.skipped }
        if (failed.isNotEmpty()) {
            HorizontalDivider()
            Text(
                "Failed (${failed.size})",
                style = MaterialTheme.typography.labelMedium,
                fontWeight = FontWeight.Medium,
            )
            failed.forEach { FailedRow(it) }
        }
    }
}

@Composable
private fun ModalityRow(modality: String, stats: EdgeMMModalityStats) {
    val pct    = (stats.passRate * 100).toInt()
    val filled = (pct / 5).coerceIn(0, 20)
    val color  = passRateColor(pct)
    val scored = stats.total - stats.skipped

    Column(modifier = Modifier.fillMaxWidth().padding(vertical = 2.dp)) {
        Row(
            modifier              = Modifier.fillMaxWidth(),
            verticalAlignment     = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Text(
                modality.replace("_", " "),
                style    = MaterialTheme.typography.bodySmall,
                modifier = Modifier.width(120.dp),
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                "█".repeat(filled) + "░".repeat(20 - filled),
                style      = MaterialTheme.typography.bodySmall,
                color      = color,
                fontFamily = FontFamily.Monospace,
                modifier   = Modifier.weight(1f),
            )
            Text(
                "$pct%",
                style      = MaterialTheme.typography.bodySmall,
                fontFamily = FontFamily.Monospace,
                color      = color,
                modifier   = Modifier.width(36.dp),
            )
            Text(
                "(${stats.passed}/$scored${if (stats.skipped > 0) "+${stats.skipped}s" else ""})",
                style    = MaterialTheme.typography.labelSmall,
                color    = MaterialTheme.colorScheme.onSurfaceVariant,
                modifier = Modifier.width(80.dp),
            )
        }
        if (stats.avgLatencyMs > 0) {
            // Quality line: score distribution + tok/s
            Row(
                modifier              = Modifier.fillMaxWidth().padding(start = 128.dp),
                horizontalArrangement = Arrangement.spacedBy(10.dp),
            ) {
                Text(
                    "med ${"%.2f".format(stats.medianScore)}  σ ${"%.2f".format(stats.scoreStdDev)}",
                    style      = MaterialTheme.typography.labelSmall,
                    fontFamily = FontFamily.Monospace,
                    color      = MaterialTheme.colorScheme.onSurfaceVariant,
                )
                if (stats.nearMissCount > 0) {
                    Text(
                        "near-miss ${stats.nearMissCount}",
                        style = MaterialTheme.typography.labelSmall,
                        color = Color(0xFFBA7517),
                    )
                }
                if (stats.avgLengthRatio > 0) {
                    Text(
                        "×${"%.1f".format(stats.avgLengthRatio)}",
                        style      = MaterialTheme.typography.labelSmall,
                        fontFamily = FontFamily.Monospace,
                        color      = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
                if (stats.avgTokensPerSec > 0) {
                    Text(
                        "${"%.1f".format(stats.avgTokensPerSec)} tok/s",
                        style      = MaterialTheme.typography.labelSmall,
                        fontFamily = FontFamily.Monospace,
                        color      = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
            }
            // Latency + infra health line
            Row(
                modifier              = Modifier.fillMaxWidth().padding(start = 128.dp),
                horizontalArrangement = Arrangement.spacedBy(10.dp),
            ) {
                Text(
                    "avg ${"%.1f".format(stats.avgLatencyMs / 1000)}s  P95 ${"%.1f".format(stats.p95LatencyMs / 1000)}s",
                    style      = MaterialTheme.typography.labelSmall,
                    fontFamily = FontFamily.Monospace,
                    color      = MaterialTheme.colorScheme.onSurfaceVariant,
                )
                if (stats.errorCount > 0) {
                    Text(
                        "err ${stats.errorCount}",
                        style = MaterialTheme.typography.labelSmall,
                        color = MaterialTheme.colorScheme.error,
                    )
                }
                if (stats.timeoutCount > 0) {
                    Text(
                        "to ${stats.timeoutCount}",
                        style = MaterialTheme.typography.labelSmall,
                        color = Color(0xFFBA7517),
                    )
                }
            }
        }
    }
}

@Composable
private fun FailedRow(result: EdgeMMResult) {
    Column(modifier = Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
        ) {
            Text(
                "${result.sample.test_id} [${result.sample.modality}]",
                style      = MaterialTheme.typography.labelSmall,
                fontFamily = FontFamily.Monospace,
                color      = MaterialTheme.colorScheme.onSurfaceVariant,
            )
            Text(
                "%.2f".format(result.score),
                style      = MaterialTheme.typography.labelSmall,
                fontFamily = FontFamily.Monospace,
                color      = Color(0xFFE24B4A),
            )
        }
        Text(
            "expected: ${result.sample.reference?.take(60) ?: ""}",
            style = MaterialTheme.typography.labelSmall,
            color = Color(0xFF639922),
        )
        Text(
            "got:      ${result.output.take(60)}",
            style = MaterialTheme.typography.labelSmall,
            color = Color(0xFFE24B4A),
        )
    }
}

private fun passRateColor(pct: Int): Color = when {
    pct >= 80 -> Color(0xFF639922)
    pct >= 60 -> Color(0xFFBA7517)
    else      -> Color(0xFFE24B4A)
}

private data class ScreenInferOut(val text: String, val promptTok: Int = 0, val completionTok: Int = 0)

private fun buildScreenModalityStats(modality: String, rs: List<EdgeMMResult>): EdgeMMModalityStats {
    val scored   = rs.filter { !it.skipped }
    val passed   = scored.count { it.passed }
    val avgScore = if (scored.isNotEmpty()) scored.sumOf { it.score } / scored.size else 0.0
    val errors   = scored.count { it.failureMode == "error" }
    val timeouts = scored.count { it.failureMode == "timeout" }

    val latencies  = scored.map { it.durationMs }.sorted()
    val avgLatency = if (latencies.isNotEmpty()) latencies.average() else 0.0

    val ratios = scored.filter { it.failureMode == null }.mapNotNull { r ->
        val refLen = r.sample.reference?.length?.takeIf { it > 0 } ?: return@mapNotNull null
        r.output.length.toDouble() / refLen
    }

    val scores  = scored.map { it.score }
    val stdDev  = if (scores.size > 1) kotlin.math.sqrt(scores.sumOf { (it - avgScore) * (it - avgScore) } / scores.size) else 0.0
    val sortedS = scores.sorted()
    val median  = if (sortedS.isEmpty()) 0.0
                  else if (sortedS.size % 2 == 0) (sortedS[sortedS.size / 2 - 1] + sortedS[sortedS.size / 2]) / 2.0
                  else sortedS[sortedS.size / 2]
    val nearMiss = scored.count { !it.passed && it.score >= 0.5 }

    val withTokens = scored.filter { it.completionTokens > 0 }
    val avgTps  = if (withTokens.isNotEmpty()) withTokens.map { it.tokensPerSec }.average() else 0.0
    val avgCtok = if (withTokens.isNotEmpty()) withTokens.map { it.completionTokens.toDouble() }.average() else 0.0
    val avgPtok = if (withTokens.isNotEmpty()) withTokens.map { it.promptTokens.toDouble() }.average() else 0.0

    return EdgeMMModalityStats(
        modality             = modality,
        total                = rs.size,
        passed               = passed,
        skipped              = rs.count { it.skipped },
        avgScore             = avgScore,
        avgLatencyMs         = avgLatency,
        p50LatencyMs         = screenPercentile(latencies, 50),
        p95LatencyMs         = screenPercentile(latencies, 95),
        errorCount           = errors,
        timeoutCount         = timeouts,
        avgLengthRatio       = if (ratios.isNotEmpty()) ratios.average() else 0.0,
        scoreStdDev          = stdDev,
        medianScore          = median,
        nearMissCount        = nearMiss,
        avgTokensPerSec      = avgTps,
        avgCompletionTokens  = avgCtok,
        avgPromptTokens      = avgPtok,
    )
}

private fun screenPercentile(sorted: List<Double>, p: Int): Double {
    if (sorted.isEmpty()) return 0.0
    val idx = ((p / 100.0) * (sorted.size - 1)).toInt().coerceIn(0, sorted.size - 1)
    return sorted[idx]
}

// ── Inference helpers ─────────────────────────────────────────────────────────

private suspend fun inferImage(
    sample: EdgeMMSample,
    modelPath: String,
): ScreenInferOut {
    if (modelPath.isEmpty()) return ScreenInferOut("__SKIP_no_model_path")
    val fileName = sample.file_name?.takeIf { it.isNotBlank() } ?: return ScreenInferOut("__SKIP_no_file_name")
    val bytes = try {
        AppContextHolder.app.assets.open("datasets/edgemmeval/$fileName").use { it.readBytes() }
    } catch (e: Exception) {
        return ScreenInferOut("__SKIP_image_not_found")
    }
    val engine = EngineHolder.loadForVision(modelPath)
    val info   = withTimeoutOrNull(30_000L) { engine.fetchModelInfo() }
        ?: return ScreenInferOut("__SKIP_fetchModelInfo_timeout")
    if (info.attributes[MetadataKeys.VISION_AVAILABLE] != MetadataValues.VALUE_TRUE) return ScreenInferOut("__SKIP_vision_not_available")
    val prompt    = sample.prompt?.takeIf { it.isNotBlank() } ?: "Describe this image."
    val exec      = ExecutionSettings(0.0f, 512, 1.0f, emptyList(), 1, emptyList())
    val textPart  = ContentPart(ContentPartType.TEXT).also { it.text       = prompt }
    val imagePart = MediaContentParts.fromImageBytes(bytes)
    val history   = listOf(ChatMessage(ChatRole.USER, listOf(textPart, imagePart), emptyList(), emptyMap()))
    val result    = withTimeoutOrNull(30_000L) { engine.runCompletion(history, exec) }
        ?: return ScreenInferOut("__TIMEOUT__")
    return ScreenInferOut(result.text.trim(), result.usage?.promptTokens ?: 0, result.usage?.completionTokens ?: 0)
}

private suspend fun inferAudio(
    sample: EdgeMMSample,
    modelPath: String,
): ScreenInferOut {
    if (modelPath.isEmpty()) return ScreenInferOut("__SKIP_no_model_path")
    val fileName = sample.file_name?.takeIf { it.isNotBlank() } ?: return ScreenInferOut("__SKIP_no_file_name")
    val bytes = try {
        AppContextHolder.app.assets.open("datasets/edgemmeval/$fileName").use { it.readBytes() }
    } catch (e: Exception) {
        return ScreenInferOut("__SKIP_audio_not_found")
    }
    val engine = EngineHolder.loadForAudio(modelPath)
    val info   = withTimeoutOrNull(30_000L) { engine.fetchModelInfo() }
        ?: return ScreenInferOut("__SKIP_fetchModelInfo_timeout")
    if (info.attributes[MetadataKeys.AUDIO_AVAILABLE] != MetadataValues.VALUE_TRUE) return ScreenInferOut("__SKIP_audio_not_available")
    val prompt    = sample.prompt?.takeIf { it.isNotBlank() } ?: "Transcribe the following audio:"
    val exec      = ExecutionSettings(0.0f, 512, 1.0f, emptyList(), 1, emptyList())
    val textPart  = ContentPart(ContentPartType.TEXT).also { it.text       = prompt }
    val audioPart = MediaContentParts.fromAudioBytes(bytes)
    val history   = listOf(ChatMessage(ChatRole.USER, listOf(textPart, audioPart), emptyList(), emptyMap()))
    val result    = withTimeoutOrNull(30_000L) { engine.runCompletion(history, exec) }
        ?: return ScreenInferOut("__TIMEOUT__")
    return ScreenInferOut(result.text.trim(), result.usage?.promptTokens ?: 0, result.usage?.completionTokens ?: 0)
}

private suspend fun inferText(
    sample: EdgeMMSample,
    engine: LiteRtLmChatCompletion,
    exec: ExecutionSettings,
): ScreenInferOut {
    val prompt = sample.prompt?.takeIf { it.isNotBlank() } ?: return ScreenInferOut("")
    val part   = ContentPart(ContentPartType.TEXT).also { it.text = prompt }
    val result = withTimeoutOrNull(30_000L) {
        engine.runCompletion(listOf(ChatMessage(ChatRole.USER, listOf(part), emptyList(), emptyMap())), exec)
    }
    return result?.let { ScreenInferOut(it.text.trim(), it.usage?.promptTokens ?: 0, it.usage?.completionTokens ?: 0) }
        ?: ScreenInferOut("__TIMEOUT__")
}

private suspend fun inferStructured(
    sample: EdgeMMSample,
    engine: LiteRtLmChatCompletion,
    exec: ExecutionSettings,
): ScreenInferOut {
    val prompt     = sample.prompt ?: return ScreenInferOut("")
    val ct         = sample.constraint_type ?: ""
    val constraint = sample.constraint ?: ""
    val hint = when (ct) {
        "JSON_SCHEMA" -> "Respond with valid JSON only matching: $constraint. No markdown."
        "REGEX"       -> "Your response must match: $constraint. Only the matching text."
        "GRAMMAR"     -> "Use ONLY grammar tokens: $constraint."
        else          -> ""
    }
    val fullPrompt = if (hint.isNotBlank()) "$hint\n\n$prompt" else prompt
    val part   = ContentPart(ContentPartType.TEXT).also { it.text = fullPrompt }
    val result = withTimeoutOrNull(30_000L) {
        engine.runCompletion(listOf(ChatMessage(ChatRole.USER, listOf(part), emptyList(), emptyMap())), exec)
    }
    return result?.let { ScreenInferOut(it.text.trim(), it.usage?.promptTokens ?: 0, it.usage?.completionTokens ?: 0) }
        ?: ScreenInferOut("__TIMEOUT__")
}

private suspend fun inferMultiTurn(
    sample: EdgeMMSample,
    engine: LiteRtLmChatCompletion,
    exec: ExecutionSettings,
    modelPath: String,
): ScreenInferOut {
    val turns    = sample.turns ?: return inferText(sample, engine, exec)
    val evalTurn = sample.eval_turn ?: turns.size

    val multiEngine = when {
        sample.needsImage && sample.needsAudio -> EngineHolder.loadForVisionAndAudio(modelPath)
        sample.needsImage                      -> EngineHolder.loadForVision(modelPath)
        sample.needsAudio                      -> EngineHolder.loadForAudio(modelPath)
        else                                   -> engine
    }

    val history = mutableListOf<ChatMessage>()

    for (turn in turns.sortedBy { it.turn }) {
        when (turn.role) {
            "system" -> {
                val p = ContentPart(ContentPartType.TEXT).also { it.text = turn.content ?: "" }
                history.add(ChatMessage(ChatRole.SYSTEM, listOf(p), emptyList(), emptyMap()))
            }
            "user" -> {
                history.add(ChatMessage(ChatRole.USER, buildScreenTurnParts(turn), emptyList(), emptyMap()))
                if (turn.turn == evalTurn) {
                    val result = withTimeoutOrNull(30_000L) { multiEngine.runCompletion(history.toList(), exec) }
                    return result?.let { ScreenInferOut(it.text.trim(), it.usage?.promptTokens ?: 0, it.usage?.completionTokens ?: 0) }
                        ?: ScreenInferOut("__TIMEOUT__")
                }
            }
            "assistant" -> {
                val response = if (turn.content == "__PLACEHOLDER__") {
                    val result = withTimeoutOrNull(30_000L) { multiEngine.runCompletion(history.toList(), exec) }
                    result?.text?.trim() ?: "__TIMEOUT__"
                } else {
                    turn.content ?: ""
                }
                val p = ContentPart(ContentPartType.TEXT).also { it.text = response }
                history.add(ChatMessage(ChatRole.ASSISTANT, listOf(p), emptyList(), emptyMap()))
            }
            "tool" -> {
                val p = ContentPart(ContentPartType.TEXT).also {
                    it.text = "[Tool result]: ${turn.content ?: ""}"
                }
                history.add(ChatMessage(ChatRole.USER, listOf(p), emptyList(), emptyMap()))
            }
        }
    }
    val result = withTimeoutOrNull(30_000L) { multiEngine.runCompletion(history.toList(), exec) }
    return result?.let { ScreenInferOut(it.text.trim(), it.usage?.promptTokens ?: 0, it.usage?.completionTokens ?: 0) }
        ?: ScreenInferOut("__TIMEOUT__")
}

private fun buildScreenTurnParts(turn: EdgeMMTurn): List<ContentPart> {
    val parts = mutableListOf<ContentPart>()
    parts.add(ContentPart(ContentPartType.TEXT).also { it.text = turn.content ?: "" })
    val media = turn.media?.takeIf { it.isNotBlank() } ?: return parts
    return try {
        val bytes = AppContextHolder.app.assets.open("datasets/edgemmeval/$media").use { it.readBytes() }
        when (turn.media_type) {
                "image" -> parts.add(MediaContentParts.fromImageBytes(bytes))
                "audio" -> parts.add(MediaContentParts.fromAudioBytes(bytes))
        }
        parts
    } catch (e: Exception) {
        parts
    }
}

private suspend fun inferToolCall(
    sample: EdgeMMSample,
    engine: LiteRtLmChatCompletion,
): ScreenInferOut {
    val tools = toScreenToolDefs(sample.tools ?: emptyList())
    val exec  = ExecutionSettings(0.0f, 512, 1.0f, emptyList(), 1, tools)

    val history: List<ChatMessage> = if (sample.turns != null) {
        val evalTurn = sample.eval_turn ?: sample.turns.size
        sample.turns.sortedBy { it.turn }
            .filter { it.turn <= evalTurn }
            .map { turn ->
                val content = if (turn.role == "tool") "[Tool result]: ${turn.content ?: ""}" else (turn.content ?: "")
                val role    = when (turn.role) {
                    "system"    -> ChatRole.SYSTEM
                    "assistant" -> ChatRole.ASSISTANT
                    else        -> ChatRole.USER
                }
                val p = ContentPart(ContentPartType.TEXT).also { it.text = content }
                ChatMessage(role, listOf(p), emptyList(), emptyMap())
            }
    } else {
        val prompt = sample.prompt?.takeIf { it.isNotBlank() } ?: return ScreenInferOut("")
        val p = ContentPart(ContentPartType.TEXT).also { it.text = prompt }
        listOf(ChatMessage(ChatRole.USER, listOf(p), emptyList(), emptyMap()))
    }

    val result = withTimeoutOrNull(30_000L) { engine.runCompletion(history, exec) }
        ?: return ScreenInferOut("__TIMEOUT__")
    val pt = result.usage?.promptTokens ?: 0
    val ct = result.usage?.completionTokens ?: 0
    if (result.finishReason != FinishReason.TOOL_CALL || result.toolCalls.isEmpty()) {
        return ScreenInferOut(result.text.trim(), pt, ct)
    }
    return try {
        val callsArr = JSONArray()
        result.toolCalls.forEach { call ->
            val fnObj = JSONObject()
            fnObj.put(JsonKeys.NAME, call.name)
            fnObj.put(JsonKeys.ARGUMENTS, JSONObject(call.arguments.toMap()))
            callsArr.put(JSONObject().apply { put(JsonKeys.FUNCTION, fnObj) })
        }
        ScreenInferOut(JSONObject().apply { put(JsonKeys.TOOL_CALLS, callsArr) }.toString(), pt, ct)
    } catch (e: Exception) {
        ScreenInferOut(result.toolCalls.firstOrNull()?.let { "__TOOL__:${it.name}" } ?: "", pt, ct)
    }
}

private fun writeEdgeMMCtrf(
    results: List<EdgeMMResult>,
    config: ResolvedConfig,
    startMs: Double,
    stopMs: Double,
    context: android.content.Context,
    timestamped: Boolean
) {
    val device  = DeviceInfo.toMap()
    val version = runCatching {
        context.packageManager.getPackageInfo(context.packageName, 0).versionName ?: "0.0"
    }.getOrDefault("0.0")

    val tests = results.map { r ->
        val extra = JSONObject().apply {
            put("step",     "connector.run_edgemm_sample")
            put("tag",      "edgemmeval")
            put("model",    config.model)
            put("backend",  config.backend)
            put("modality", r.sample.modality)
            put("test_id",  r.sample.test_id)
            put("score",    r.score)
            put("metric",   r.metric)
            if (r.skipped) put("skip_reason", r.skipReason ?: "skipped")
            if (r.completionTokens > 0) {
                put("tokens_per_sec",    r.tokensPerSec)
                put("completion_tokens", r.completionTokens)
                put("prompt_tokens",     r.promptTokens)
            }
            device.forEach { (k, v) -> put("device_$k", v) }
        }
        JSONObject().apply {
            put("name",     "edgemmeval · ${r.sample.test_id}")
            put("status",   if (r.skipped) "skipped" else if (r.passed) "passed" else "failed")
            put("duration", r.durationMs.toLong())
            put("suite",    "EdgeMMEval / ${r.sample.modality}")
            put("extra",    extra)
            if (!r.passed && !r.skipped && r.output.isNotEmpty()) {
                put("message", "expected: ${r.sample.reference?.take(100) ?: ""} | got: ${r.output.take(100)}")
            }
        }
    }

    val passed  = tests.count { it.optString("status") == "passed" }
    val failed  = tests.count { it.optString("status") == "failed" }
    val skipped = tests.count { it.optString("status") == "skipped" }

    val payload = JSONObject().apply {
        put("results", JSONObject().apply {
            put("tool", JSONObject().apply {
                put("name", "LiteKernel Sample"); put("version", version)
            })
            put("summary", JSONObject().apply {
                put("tests",   tests.size)
                put("passed",  passed)
                put("failed",  failed)
                put("pending", 0)
                put("skipped", skipped)
                put("other",   0)
                put("start",   startMs.toLong())
                put("stop",    stopMs.toLong())
            })
            put("environment", JSONObject().apply {
                put("appName",    "LiteKernel Sample")
                put("appVersion", version)
                put("osPlatform", "Android")
                put("osVersion",  android.os.Build.VERSION.RELEASE)
                put("buildName",  android.os.Build.MODEL)
            })
            put("tests", JSONArray(tests))
        })
    }
    ReportStore.write(payload.toString(2), context, timestamped)
}

private fun toScreenToolDefs(defs: List<EdgeMMToolDef>): List<ToolDefinition> =
    defs.mapNotNull { d ->
        val fn       = d.fn ?: return@mapNotNull null
        val props    = fn.parameters?.properties ?: emptyMap()
        val required = fn.parameters?.required?.toSet() ?: emptySet()
        val params   = props.map { (pname, prop) ->
            ToolParameter(pname, ToolParameterType.STRING, prop.description ?: "").also {
                it.required = pname in required
                it.enumValues = prop.enumValues ?: emptyList()
            }
        }
        ToolDefinition(fn.name ?: "", fn.description ?: "", params)
    }
