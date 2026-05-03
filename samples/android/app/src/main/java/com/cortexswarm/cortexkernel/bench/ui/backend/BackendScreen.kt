package com.cortexswarm.cortexkernel.bench.ui.backend

import android.os.SystemClock
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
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
import com.cortexswarm.cortexkernel.bench.harness.BackendProber
import com.cortexswarm.cortexkernel.bench.harness.DeviceInfo
import com.cortexswarm.cortexkernel.bench.harness.EngineHolder
import com.cortexswarm.cortexkernel.bench.harness.ModelPathResolver
import com.cortexswarm.cortexkernel.bench.harness.ResolvedConfig
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.util.concurrent.CountDownLatch

private data class BackendResult(
    val backend: String,
    val available: Boolean,
    val ttftMs: Double = 0.0,
    val totalMs: Double = 0.0,
    val tokenCount: Int = 0,
    val tokensPerSec: Double = 0.0,
    val error: String? = null
)

@Composable
fun BackendScreen(config: ResolvedConfig) {
    val scope = rememberCoroutineScope()
    val app   = AppContextHolder.app

    var prompt       by remember { mutableStateOf("Say hello in one sentence.") }
    var isRunning    by remember { mutableStateOf(false) }
    var status       by remember { mutableStateOf("") }
    var errorMessage by remember { mutableStateOf<String?>(null) }
    var results      by remember { mutableStateOf<List<BackendResult>>(emptyList()) }
    val deviceInfo   = remember { DeviceInfo.toMap() }

    val relativePath = config.model.takeIf { it != "default" }
        ?: "litertlm/gemma-4-E2B-it.litertlm"
    val modelPath    = ModelPathResolver.resolve(app, relativePath)

    fun runBackend(backend: String, onResult: (BackendResult) -> Unit) {
        scope.launch(Dispatchers.IO) {
            try {
                withContext(Dispatchers.Main) { status = "Loading $backend engine…" }
                val key = EngineHolder.keyFor(modelPath, backend)
                val engine = try {
                    EngineHolder.load(modelPath, backend)
                } catch (e: Throwable) {
                    onResult(BackendResult(backend, false, error = "Not supported: ${e.message}"))
                    return@launch
                }

                withContext(Dispatchers.Main) { status = "Running inference on $backend…" }

                val userPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = prompt }
                val messages = listOf(ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap()))
                val exec     = ExecutionSettings(config.temperature, config.maxTokens, 1.0f, emptyList(), 1, emptyList())

                var firstChunkNs = -1L
                var tokenCount   = 0
                var responseErr: String? = null
                val latch = CountDownLatch(1)

                val t0 = SystemClock.elapsedRealtimeNanos()
                engine.runCompletionStreaming(messages, exec, object : StreamingListener {
                    override fun onChunk(chunk: StreamChunk) {
                        if (firstChunkNs < 0) firstChunkNs = SystemClock.elapsedRealtimeNanos() - t0
                        tokenCount++
                    }
                    override fun onComplete(usage: TokenUsage?) { latch.countDown() }
                    override fun onError(message: String) { responseErr = message; latch.countDown() }
                })
                latch.await()
                val totalNs = SystemClock.elapsedRealtimeNanos() - t0

                EngineHolder.unload(key)

                if (responseErr != null) {
                    onResult(BackendResult(backend, true, error = responseErr))
                    return@launch
                }

                val totalMs      = totalNs / 1_000_000.0
                val firstChunkMs = firstChunkNs / 1_000_000.0
                val decodeMs     = totalMs - firstChunkMs
                val tps          = if (decodeMs > 0) tokenCount * 1000.0 / decodeMs else 0.0
                onResult(BackendResult(backend, true, firstChunkMs, totalMs, tokenCount, tps))
            } catch (e: Throwable) {
                onResult(BackendResult(backend, false, error = "Not supported: ${e.message}"))
            }
        }
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        Text("Device: ${deviceInfo["model"] ?: "unknown"}",
             style = MaterialTheme.typography.bodySmall,
             color = MaterialTheme.colorScheme.onSurfaceVariant)
        Text("SoC: ${deviceInfo["soc_model"] ?: "unknown"}",
             style = MaterialTheme.typography.bodySmall,
             color = MaterialTheme.colorScheme.onSurfaceVariant)

        HorizontalDivider()

        OutlinedTextField(
            value         = prompt,
            onValueChange = { prompt = it },
            label         = { Text("Inference Prompt") },
            modifier      = Modifier.fillMaxWidth(),
            minLines      = 2,
            maxLines      = 4,
            enabled       = !isRunning
        )

        if (status.isNotEmpty()) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                if (isRunning) CircularProgressIndicator(modifier = Modifier.size(16.dp), strokeWidth = 2.dp)
                Text(status, style = MaterialTheme.typography.bodySmall,
                     color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        }

        errorMessage?.let {
            Text(it, style = MaterialTheme.typography.bodySmall,
                 color = MaterialTheme.colorScheme.error)
        }

        if (results.isNotEmpty()) {
            Column(
                modifier = Modifier
                    .weight(1f)
                    .fillMaxWidth()
                    .border(0.5.dp, MaterialTheme.colorScheme.outlineVariant, RoundedCornerShape(8.dp))
                    .padding(12.dp)
                    .verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                results.forEach { r -> BackendResultCard(r) }
            }
        } else {
            Box(
                modifier = Modifier.weight(1f).fillMaxWidth()
                    .border(0.5.dp, MaterialTheme.colorScheme.outlineVariant, RoundedCornerShape(8.dp))
                    .padding(12.dp),
                contentAlignment = Alignment.Center
            ) {
                Text("Tap a button to test a backend",
                     style = MaterialTheme.typography.bodySmall,
                     color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        }

        val backends = listOf("cpu", "gpu", "npu", "auto")
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            backends.forEach { backend ->
                Button(
                    onClick = {
                        isRunning    = true
                        errorMessage = null
                        status       = ""
                        runBackend(backend) { result ->
                            scope.launch(Dispatchers.Main) {
                                results = results.filter { it.backend != backend } + result
                                isRunning = false
                                status = ""
                            }
                        }
                    },
                    enabled  = !isRunning,
                    modifier = Modifier.weight(1f)
                ) { Text(backend.uppercase()) }
            }
        }

        Button(
            onClick = {
                isRunning    = true
                errorMessage = null
                results      = emptyList()
                status       = ""
                val backendsToTest = backends
                var remaining = backendsToTest.size
                val collected = mutableListOf<BackendResult>()
                backendsToTest.forEach { backend ->
                    runBackend(backend) { result ->
                        scope.launch(Dispatchers.Main) {
                            collected.add(result)
                            remaining--
                            if (remaining == 0) {
                                results   = collected.sortedBy { it.backend }
                                isRunning = false
                                status    = ""
                            }
                        }
                    }
                }
            },
            enabled  = !isRunning,
            modifier = Modifier.fillMaxWidth()
        ) { Text("Compare All Backends") }
    }
}

@Composable
private fun BackendResultCard(result: BackendResult) {
    val borderColor = when {
        !result.available || result.error != null -> MaterialTheme.colorScheme.error
        else -> MaterialTheme.colorScheme.primary
    }
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .border(0.5.dp, borderColor, RoundedCornerShape(8.dp))
            .padding(10.dp),
        verticalArrangement = Arrangement.spacedBy(4.dp)
    ) {
        Text(result.backend.uppercase(),
             style      = MaterialTheme.typography.labelMedium,
             fontWeight = FontWeight.Bold,
             color      = borderColor)
        if (!result.available) {
            Text("Not available", style = MaterialTheme.typography.bodySmall,
                 color = MaterialTheme.colorScheme.error)
        } else if (result.error != null) {
            Text("Error: ${result.error}", style = MaterialTheme.typography.bodySmall,
                 color = MaterialTheme.colorScheme.error)
        } else {
            Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                MetricCell("TTFT",   "${result.ttftMs.toLong()}ms")
                MetricCell("Total",  "${result.totalMs.toLong()}ms")
                MetricCell("Tokens", "${result.tokenCount}")
                MetricCell("Tok/s",  "%.1f".format(result.tokensPerSec))
            }
        }
    }
}

@Composable
private fun MetricCell(label: String, value: String) {
    Column(horizontalAlignment = Alignment.CenterHorizontally) {
        Text(label,
             style = MaterialTheme.typography.labelSmall,
             color = MaterialTheme.colorScheme.onSurfaceVariant)
        Text(value,
             style      = MaterialTheme.typography.bodySmall,
             fontFamily = FontFamily.Monospace,
             fontWeight = FontWeight.Medium)
    }
}
