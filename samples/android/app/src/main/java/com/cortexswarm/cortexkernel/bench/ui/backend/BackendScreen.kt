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
import com.cortexswarm.cortexkernel.bench.harness.DeviceInfo
import com.cortexswarm.cortexkernel.bench.harness.EngineHolder
import com.cortexswarm.cortexkernel.bench.harness.ModelPathResolver
import com.cortexswarm.cortexkernel.bench.harness.ResolvedConfig
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.util.concurrent.CountDownLatch

private data class BackendResult(
    val backend:        String,
    val available:      Boolean,
    val ttftMs:         Double  = 0.0,
    val totalMs:        Double  = 0.0,
    val tokenCount:     Int     = 0,
    val tokensPerSec:   Double  = 0.0,
    val actualBackend:  String  = "",
    val backendTier:    String  = "",
    val contextWindow:  String  = "",
    val supportsVision: Boolean = false,
    val supportsAudio:  Boolean = false,
    // reflects what was actually sent
    val hadImage:       Boolean = false,
    val hadAudio:       Boolean = false,
    val error:          String? = null
)

@Composable
fun BackendScreen(config: ResolvedConfig) {
    val scope      = rememberCoroutineScope()
    val app        = AppContextHolder.app
    var prompt     by remember { mutableStateOf("Say hello in one sentence.") }
    var hasImage   by remember { mutableStateOf(false) }
    var hasAudio   by remember { mutableStateOf(false) }
    var isRunning  by remember { mutableStateOf(false) }
    var status     by remember { mutableStateOf("") }
    var results    by remember { mutableStateOf<List<BackendResult>>(emptyList()) }
    val deviceInfo = remember { DeviceInfo.toMap() }
    val isEmulator = remember { DeviceInfo.isEmulator }

    val relativePath = config.model.takeIf { it != "default" }
        ?: "litertlm/gemma-4-E2B-it.litertlm"
    val modelPath = ModelPathResolver.resolve(app, relativePath)
    val modelName = relativePath.substringAfterLast("/")

    suspend fun runBackend(backend: String): BackendResult {
        withContext(Dispatchers.Main) { status = "Loading $backend engine…" }
        val key    = EngineHolder.keyForModalities(modelPath, backend, hasImage, hasAudio)
        val engine = try {
            EngineHolder.loadWithModalities(modelPath, backend, hasImage, hasAudio)
        } catch (e: Throwable) {
            return BackendResult(backend, available = false, error = e.message)
        }

        val attrs          = withContext(Dispatchers.IO) {
            runCatching { engine.fetchModelInfo().attributes }.getOrDefault(emptyMap())
        }
        val actualBackend  = attrs["accelerator"] ?: backend
        val backendTier    = attrs["backendTier"]  ?: ""
        val contextWindow  = attrs["contextWindowTokens"] ?: ""
        val supportsVision = attrs["supports_vision"] == "true"
        val supportsAudio  = attrs["supports_audio"]  == "true"

        withContext(Dispatchers.Main) { status = "Running inference on $backend…" }

        // Build message parts: image → audio → text (order matters for some models)
        val parts = mutableListOf<ContentPart>()
        if (hasImage) {
            val bytes = withContext(Dispatchers.IO) {
                app.assets.open("datasets/fixtures/images/sample_image.jpg").readBytes()
            }
            parts.add(ContentPart(ContentPartType.IMAGE, emptyMap()).also { it.imageBytes = bytes.toList() })
        }
        if (hasAudio) {
            val bytes = withContext(Dispatchers.IO) {
                app.assets.open("datasets/fixtures/audio/sample_audio.wav").readBytes()
            }
            parts.add(ContentPart(ContentPartType.AUDIO, emptyMap()).also { it.audioBytes = bytes.toList() })
        }
        parts.add(ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = prompt })

        val messages = listOf(ChatMessage(ChatRole.USER, parts, emptyList(), emptyMap()))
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
            override fun onError(message: String)       { responseErr = message; latch.countDown() }
        })
        latch.await()
        val totalNs = SystemClock.elapsedRealtimeNanos() - t0
        EngineHolder.unload(key)

        if (responseErr != null) {
            return BackendResult(backend, available = true, error = responseErr,
                actualBackend = actualBackend, backendTier = backendTier,
                contextWindow = contextWindow, supportsVision = supportsVision,
                supportsAudio = supportsAudio, hadImage = hasImage, hadAudio = hasAudio)
        }

        val totalMs      = totalNs / 1_000_000.0
        val firstChunkMs = firstChunkNs / 1_000_000.0
        val decodeMs     = totalMs - firstChunkMs
        val tps          = if (decodeMs > 0) tokenCount * 1000.0 / decodeMs else 0.0
        return BackendResult(
            backend        = backend,
            available      = true,
            ttftMs         = firstChunkMs,
            totalMs        = totalMs,
            tokenCount     = tokenCount,
            tokensPerSec   = tps,
            actualBackend  = actualBackend,
            backendTier    = backendTier,
            contextWindow  = contextWindow,
            supportsVision = supportsVision,
            supportsAudio  = supportsAudio,
            hadImage       = hasImage,
            hadAudio       = hasAudio
        )
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(16.dp)
            .verticalScroll(rememberScrollState()),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        // ── Device info ──────────────────────────────────────────────────────
        Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
            Text("${deviceInfo["manufacturer"] ?: ""} ${deviceInfo["model"] ?: "unknown"}",
                 style = MaterialTheme.typography.bodySmall,
                 color = MaterialTheme.colorScheme.onSurfaceVariant)
            Text("SoC: ${deviceInfo["soc_model"] ?: "unknown"}  |  ABI: ${deviceInfo["cpu_abi"] ?: "unknown"}",
                 style = MaterialTheme.typography.bodySmall,
                 color = MaterialTheme.colorScheme.onSurfaceVariant)
            Text("OS: ${deviceInfo["os_version"] ?: "unknown"}",
                 style = MaterialTheme.typography.bodySmall,
                 color = MaterialTheme.colorScheme.onSurfaceVariant)
            Text("Model: $modelName",
                 style = MaterialTheme.typography.bodySmall,
                 color = MaterialTheme.colorScheme.onSurfaceVariant)
        }

        HorizontalDivider()

        if (isEmulator) {
            Text("Emulator detected — Image attachment disabled (vision uses GPU, crashes on goldfish/ranchu).",
                 style = MaterialTheme.typography.bodySmall,
                 color = MaterialTheme.colorScheme.error)
        }

        // ── Prompt + attachments ─────────────────────────────────────────────
        OutlinedTextField(
            value         = prompt,
            onValueChange = { prompt = it },
            label         = { Text("Prompt") },
            modifier      = Modifier.fillMaxWidth(),
            minLines      = 2,
            maxLines      = 5,
            enabled       = !isRunning
        )

        Row(
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalAlignment     = Alignment.CenterVertically
        ) {
            FilterChip(
                selected  = hasImage,
                onClick   = { hasImage = !hasImage },
                label     = { Text("Image") },
                enabled   = !isRunning && !isEmulator,
                leadingIcon = {
                    Text(if (hasImage) "📷" else "🖼️",
                         style = MaterialTheme.typography.bodySmall)
                }
            )
            FilterChip(
                selected  = hasAudio,
                onClick   = { hasAudio = !hasAudio },
                label     = { Text("Audio") },
                enabled   = !isRunning,
                leadingIcon = {
                    Text(if (hasAudio) "🎵" else "🔇",
                         style = MaterialTheme.typography.bodySmall)
                }
            )
            if (hasImage || hasAudio) {
                val attached = buildList {
                    if (hasImage) add("sample_image.jpg")
                    if (hasAudio) add("sample_audio.wav")
                }
                Text(attached.joinToString(", "),
                     style = MaterialTheme.typography.labelSmall,
                     color = MaterialTheme.colorScheme.primary)
            }
        }

        // ── Status ────────────────────────────────────────────────────────────
        if (status.isNotEmpty()) {
            Row(
                verticalAlignment     = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                if (isRunning) CircularProgressIndicator(modifier = Modifier.size(16.dp), strokeWidth = 2.dp)
                Text(status, style = MaterialTheme.typography.bodySmall,
                     color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        }

        // ── Results ───────────────────────────────────────────────────────────
        if (results.isNotEmpty()) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .border(0.5.dp, MaterialTheme.colorScheme.outlineVariant, RoundedCornerShape(8.dp))
                    .padding(12.dp),
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                results.forEach { r -> BackendResultCard(r) }
            }
        } else {
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .border(0.5.dp, MaterialTheme.colorScheme.outlineVariant, RoundedCornerShape(8.dp))
                    .padding(12.dp),
                contentAlignment = Alignment.Center
            ) {
                Text("Tap a button to run inference",
                     style = MaterialTheme.typography.bodySmall,
                     color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        }

        // ── Backend buttons ───────────────────────────────────────────────────
        val backends = listOf("cpu", "gpu", "npu", "auto")
        // GPU/NPU/AUTO crash on emulator even for text; image additionally requires GPU.
        val safeOnEmulator = setOf("cpu")
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            backends.forEach { backend ->
                val allowed = !isEmulator || backend in safeOnEmulator
                Button(
                    onClick = {
                        isRunning = true
                        scope.launch(Dispatchers.IO) {
                            val result = try { runBackend(backend) }
                            catch (e: Throwable) { BackendResult(backend, false, error = e.message) }
                            withContext(Dispatchers.Main) {
                                results   = results.filter { it.backend != backend } + result
                                isRunning = false
                                status    = ""
                            }
                        }
                    },
                    enabled  = !isRunning && allowed,
                    modifier = Modifier.weight(1f)
                ) { Text(backend.uppercase()) }
            }
        }

        Button(
            onClick = {
                isRunning = true
                results   = emptyList()
                val compareBackends = if (isEmulator) listOf("cpu") else backends
                scope.launch(Dispatchers.IO) {
                    val collected = mutableListOf<BackendResult>()
                    for (backend in compareBackends) {
                        val result = try { runBackend(backend) }
                        catch (e: Throwable) { BackendResult(backend, false, error = e.message) }
                        collected.add(result)
                        withContext(Dispatchers.Main) { results = collected.toList() }
                    }
                    withContext(Dispatchers.Main) { isRunning = false; status = "" }
                }
            },
            enabled  = !isRunning,
            modifier = Modifier.fillMaxWidth()
        ) { Text("Compare All Backends") }
    }
}

@Composable
private fun BackendResultCard(result: BackendResult) {
    val ok          = result.available && result.error == null
    val borderColor = if (ok) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.error

    Column(
        modifier = Modifier
            .fillMaxWidth()
            .border(0.5.dp, borderColor, RoundedCornerShape(8.dp))
            .padding(10.dp),
        verticalArrangement = Arrangement.spacedBy(4.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(result.backend.uppercase(),
                 style = MaterialTheme.typography.labelMedium,
                 fontWeight = FontWeight.Bold,
                 color = borderColor)
            if (ok && result.actualBackend.isNotEmpty()) {
                val tierLabel = when (result.backendTier) {
                    "cpu_fallback" -> " ⚠ fallback"
                    "text_only"    -> " ⚠ text-only"
                    else           -> ""
                }
                Text("→ ${result.actualBackend.uppercase()}$tierLabel",
                     style = MaterialTheme.typography.labelSmall,
                     color = if (result.backendTier == "requested" || result.backendTier.isEmpty())
                                 MaterialTheme.colorScheme.onSurfaceVariant
                             else
                                 MaterialTheme.colorScheme.error)
            }
        }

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
            val tags = buildList {
                if (result.contextWindow.isNotEmpty() && result.contextWindow != "unknown")
                    add("CTX ${result.contextWindow}")
                if (result.hadImage)       add("📷 image")
                if (result.hadAudio)       add("🎵 audio")
                if (result.supportsVision && !result.hadImage) add("Vision ✓")
                if (result.supportsAudio  && !result.hadAudio) add("Audio ✓")
            }
            if (tags.isNotEmpty()) {
                Text(tags.joinToString("  ·  "),
                     style = MaterialTheme.typography.labelSmall,
                     color = MaterialTheme.colorScheme.onSurfaceVariant)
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
