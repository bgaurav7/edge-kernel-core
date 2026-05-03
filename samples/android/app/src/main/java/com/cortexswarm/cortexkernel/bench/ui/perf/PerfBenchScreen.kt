package com.cortexswarm.cortexkernel.bench.ui.perf

import android.os.SystemClock
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatMessage
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatRole
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPart
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPartType
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ExecutionSettings
import com.cortexswarm.com.cortexswarm.cortexkernel.core.StreamChunk
import com.cortexswarm.com.cortexswarm.cortexkernel.core.StreamingListener
import com.cortexswarm.com.cortexswarm.cortexkernel.core.TokenUsage
import com.cortexswarm.cortexkernel.bench.harness.AppContextHolder
import com.cortexswarm.cortexkernel.bench.harness.EngineHolder
import com.cortexswarm.cortexkernel.bench.harness.ModelPathResolver
import com.cortexswarm.cortexkernel.bench.harness.ResolvedConfig
import com.cortexswarm.cortexkernel.bench.harness.bench.BenchAccumulator
import com.cortexswarm.cortexkernel.bench.harness.bench.BenchPrompts
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.util.concurrent.CountDownLatch

private data class IterRow(
    val iteration: Int,
    val isWarmup: Boolean,
    val ttftMs: Long,
    val totalMs: Long,
    val tokenCount: Int,
    val memDeltaMb: Long
)

@Composable
fun PerfBenchScreen(config: ResolvedConfig) {
    val scope = rememberCoroutineScope()
    val app   = AppContextHolder.app

    var iterations   by remember { mutableStateOf(10) }
    var warmupCount  by remember { mutableStateOf(2) }
    var promptType   by remember { mutableStateOf("short") }
    var isRunning    by remember { mutableStateOf(false) }
    var status       by remember { mutableStateOf("") }
    var rows         by remember { mutableStateOf<List<IterRow>>(emptyList()) }
    var summary      by remember { mutableStateOf<BenchAccumulator?>(null) }
    var doneCount    by remember { mutableStateOf(0) }

    val rel       = config.model.takeIf { it != "default" } ?: "litertlm/gemma-4-E2B-it.litertlm"
    val modelPath = ModelPathResolver.resolve(app, rel)

    fun startBench() {
        isRunning = true
        status    = "Starting…"
        rows      = emptyList()
        summary   = null
        doneCount = 0

        scope.launch(Dispatchers.IO) {
            try {
                val engine = try {
                    EngineHolder.load(modelPath, config.backend)
                } catch (e: Throwable) {
                    EngineHolder.load(modelPath, "cpu")
                }

                val history  = mutableListOf<ChatMessage>()
                val prompt   = if (promptType == "long") BenchPrompts.LONG else BenchPrompts.SHORT
                val exec     = ExecutionSettings(1.0f, 512, 1.0f, emptyList(), 1, emptyList())
                val acc      = BenchAccumulator(iterations, warmupCount)
                val userPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = prompt }
                val userMsg  = ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap())

                // Warmup
                for (w in 1..warmupCount) {
                    withContext(Dispatchers.Main) { status = "Warmup $w/$warmupCount…" }
                    val snapshot = history.toMutableList().also { it.add(userMsg) }
                    val t0 = SystemClock.elapsedRealtimeNanos()
                    var ttftNs = -1L
                    var cnt    = 0
                    val latch  = CountDownLatch(1)
                    engine.runCompletionStreaming(snapshot, exec, object : StreamingListener {
                        override fun onChunk(chunk: StreamChunk) {
                            if (ttftNs < 0) ttftNs = SystemClock.elapsedRealtimeNanos() - t0
                            cnt++
                        }
                        override fun onComplete(usage: TokenUsage?) { latch.countDown() }
                        override fun onError(message: String)       { latch.countDown() }
                    })
                    latch.await()
                    val totalNs = SystemClock.elapsedRealtimeNanos() - t0
                    val row = IterRow(-(warmupCount - w + 1), true,
                        ttftNs / 1_000_000L, totalNs / 1_000_000L, cnt, 0L)
                    withContext(Dispatchers.Main) { rows = rows + row }
                }

                // Measured
                for (i in 0 until iterations) {
                    withContext(Dispatchers.Main) { status = "Running ${i + 1}/$iterations…" }
                    val snapshot     = history.toMutableList().also { it.add(userMsg) }
                    val memBefore    = Runtime.getRuntime().let { it.totalMemory() - it.freeMemory() } / 1_048_576L
                    var firstChunkNs = -1L
                    var cnt          = 0
                    val latch        = CountDownLatch(1)

                    val t0 = SystemClock.elapsedRealtimeNanos()
                    engine.runCompletionStreaming(snapshot, exec, object : StreamingListener {
                        override fun onChunk(chunk: StreamChunk) {
                            if (firstChunkNs < 0) firstChunkNs = SystemClock.elapsedRealtimeNanos() - t0
                            cnt++
                        }
                        override fun onComplete(usage: TokenUsage?) { latch.countDown() }
                        override fun onError(message: String)       { latch.countDown() }
                    })
                    latch.await()
                    val totalNs  = SystemClock.elapsedRealtimeNanos() - t0
                    val memAfter = Runtime.getRuntime().let { it.totalMemory() - it.freeMemory() } / 1_048_576L

                    val effectiveTtft = if (firstChunkNs > 0) firstChunkNs else totalNs
                    acc.record(effectiveTtft, totalNs, cnt, memAfter - memBefore)

                    val row = IterRow(i + 1, false,
                        effectiveTtft / 1_000_000L, totalNs / 1_000_000L, cnt, memAfter - memBefore)
                    withContext(Dispatchers.Main) {
                        rows = rows + row
                        doneCount = i + 1
                    }
                }

                withContext(Dispatchers.Main) {
                    summary   = acc
                    isRunning = false
                    status    = "Done"
                }
            } catch (e: Throwable) {
                withContext(Dispatchers.Main) {
                    status    = "Error: ${e.message}"
                    isRunning = false
                }
            }
        }
    }

    LazyColumn(
        modifier            = Modifier.fillMaxSize().padding(horizontal = 16.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp),
        contentPadding      = PaddingValues(vertical = 12.dp)
    ) {
        // Config chips
        item {
            Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                Text("Iterations", style = MaterialTheme.typography.labelMedium)
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    listOf(5, 10, 20).forEach { n ->
                        FilterChip(
                            selected = iterations == n,
                            onClick  = { if (!isRunning) iterations = n },
                            label    = { Text("$n") },
                            enabled  = !isRunning
                        )
                    }
                }
                Text("Warmup", style = MaterialTheme.typography.labelMedium)
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    listOf(1, 2).forEach { w ->
                        FilterChip(
                            selected = warmupCount == w,
                            onClick  = { if (!isRunning) warmupCount = w },
                            label    = { Text("$w") },
                            enabled  = !isRunning
                        )
                    }
                }
                Text("Prompt", style = MaterialTheme.typography.labelMedium)
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    listOf("short", "long").forEach { p ->
                        FilterChip(
                            selected = promptType == p,
                            onClick  = { if (!isRunning) promptType = p },
                            label    = { Text(p.replaceFirstChar { it.uppercase() }) },
                            enabled  = !isRunning
                        )
                    }
                }
            }
        }

        // Summary card
        summary?.let { acc ->
            item {
                val ttftMs  = acc.ttftStats().toMs()
                val totalMs = acc.totalStats().toMs()
                ElevatedCard(modifier = Modifier.fillMaxWidth()) {
                    Column(modifier = Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        Text("Summary", style = MaterialTheme.typography.labelLarge)
                        Row(
                            modifier                = Modifier.fillMaxWidth(),
                            horizontalArrangement   = Arrangement.SpaceEvenly
                        ) {
                            StatCard("TTFT med",  "${ttftMs.median}ms")
                            StatCard("TTFT p95",  "${ttftMs.p95}ms")
                            StatCard("Tok/s",     "%.1f".format(acc.tokensPerSecMedian()))
                        }
                        Row(
                            modifier              = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceEvenly
                        ) {
                            StatCard("Total med", "${totalMs.median}ms")
                            StatCard("Total p95", "${totalMs.p95}ms")
                            StatCard("Mem Δmax",  "${acc.memDeltaMax()}MB")
                        }
                    }
                }
            }
        }

        // Table header
        item {
            HorizontalDivider()
            Row(modifier = Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
                TableCell("#",     weight = 0.12f, header = true)
                TableCell("TTFT",  weight = 0.22f, header = true)
                TableCell("Total", weight = 0.22f, header = true)
                TableCell("Tok/s", weight = 0.22f, header = true)
                TableCell("Mem Δ", weight = 0.22f, header = true)
            }
            HorizontalDivider()
        }

        // Iteration rows
        items(rows) { row ->
            val alpha = if (row.isWarmup) 0.4f else 1.0f
            val label = if (row.isWarmup) "W${-row.iteration}" else "${row.iteration}"
            val decNs = (row.totalMs - row.ttftMs).coerceAtLeast(1L)
            val tps   = if (decNs > 0) row.tokenCount * 1000.0 / decNs else 0.0
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .alpha(alpha)
                    .padding(vertical = 2.dp)
            ) {
                TableCell(label,              weight = 0.12f)
                TableCell("${row.ttftMs}ms",  weight = 0.22f)
                TableCell("${row.totalMs}ms", weight = 0.22f)
                TableCell("%.1f".format(tps), weight = 0.22f)
                TableCell("${row.memDeltaMb}MB", weight = 0.22f)
            }
        }

        // Run button
        item {
            Spacer(Modifier.height(4.dp))
            Button(
                onClick  = { startBench() },
                enabled  = !isRunning,
                modifier = Modifier.fillMaxWidth()
            ) {
                if (isRunning) {
                    CircularProgressIndicator(
                        modifier    = Modifier.size(16.dp),
                        strokeWidth = 2.dp,
                        color       = MaterialTheme.colorScheme.onPrimary
                    )
                    Spacer(Modifier.width(8.dp))
                    Text("Running $doneCount/$iterations…")
                } else {
                    Text("Run bench ($iterations iter, $warmupCount warmup)")
                }
            }
        }

        // Status text
        if (status.isNotEmpty()) {
            item {
                Text(
                    text  = status,
                    style = MaterialTheme.typography.bodySmall,
                    color = if (status.startsWith("Error"))
                        MaterialTheme.colorScheme.error
                    else
                        MaterialTheme.colorScheme.onSurfaceVariant
                )
            }
        }
    }
}

@Composable
private fun StatCard(label: String, value: String) {
    Column(
        horizontalAlignment = Alignment.CenterHorizontally,
        modifier = Modifier
            .background(MaterialTheme.colorScheme.surfaceVariant, RoundedCornerShape(6.dp))
            .padding(horizontal = 8.dp, vertical = 5.dp)
    ) {
        Text(label, style = MaterialTheme.typography.labelSmall,
             color = MaterialTheme.colorScheme.onSurfaceVariant)
        Text(value, style = MaterialTheme.typography.bodySmall,
             fontFamily = FontFamily.Monospace, fontWeight = FontWeight.Medium)
    }
}

@Composable
private fun RowScope.TableCell(text: String, weight: Float, header: Boolean = false) {
    Text(
        text     = text,
        modifier = Modifier.weight(weight),
        style    = if (header) MaterialTheme.typography.labelSmall
                   else        MaterialTheme.typography.bodySmall,
        fontFamily   = if (header) null else FontFamily.Monospace,
        fontWeight   = if (header) FontWeight.SemiBold else FontWeight.Normal,
        color        = if (header) MaterialTheme.colorScheme.onSurfaceVariant
                       else        MaterialTheme.colorScheme.onSurface
    )
}
