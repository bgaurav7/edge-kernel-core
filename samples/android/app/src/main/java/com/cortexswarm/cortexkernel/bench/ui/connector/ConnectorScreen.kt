package com.cortexswarm.cortexkernel.bench.ui.connector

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

@Composable
fun ConnectorScreen(config: ResolvedConfig) {
    val scope      = rememberCoroutineScope()
    val app        = AppContextHolder.app
    val isEmulator = remember { DeviceInfo.isEmulator }

    var prompt       by remember { mutableStateOf("") }
    var response     by remember { mutableStateOf("") }
    var streaming    by remember { mutableStateOf(true) }
    var isLoading    by remember { mutableStateOf(false) }
    var hasImage     by remember { mutableStateOf(false) }
    var hasAudio     by remember { mutableStateOf(false) }
    var ttftMs       by remember { mutableStateOf(-1.0) }
    var totalMs      by remember { mutableStateOf(-1.0) }
    var tokenCount   by remember { mutableStateOf(0) }
    var tokensPerSec by remember { mutableStateOf(0.0) }
    var errorMessage   by remember { mutableStateOf<String?>(null) }
    var engineLoading  by remember { mutableStateOf(false) }
    var engineStatus   by remember { mutableStateOf("") }
    val chatHistory    = remember { mutableListOf<ChatMessage>() }

    val relativePath = config.model.takeIf { it != "default" }
        ?: "litertlm/gemma-4-E2B-it.litertlm"
    val modelPath = ModelPathResolver.resolve(app, relativePath)

    // Engine key changes when modalities change — triggers re-load
    val engineKey = remember(modelPath, config.backend, hasImage, hasAudio) {
        EngineHolder.keyForModalities(modelPath, config.backend, hasImage, hasAudio)
    }

    LaunchedEffect(engineKey) {
        if (EngineHolder.get(engineKey) == null) {
            engineLoading = true
            engineStatus  = "Loading model…"
            withContext(Dispatchers.IO) {
                EngineHolder.loadWithModalities(modelPath, config.backend, hasImage, hasAudio)
            }
            engineLoading = false
            engineStatus  = ""
            errorMessage  = null
        }
    }

    fun resetConversation() {
        chatHistory.clear()
        response     = ""
        prompt       = ""
        errorMessage = null
        ttftMs       = -1.0
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        if (engineLoading) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                CircularProgressIndicator(modifier = Modifier.size(16.dp), strokeWidth = 2.dp)
                Text(engineStatus,
                     style = MaterialTheme.typography.bodySmall,
                     color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
        }

        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Text("Streaming", style = MaterialTheme.typography.bodySmall)
            Switch(checked = streaming, onCheckedChange = { streaming = it },
                   enabled = !isLoading && !engineLoading)
        }

        // Response area
        Box(
            modifier = Modifier
                .weight(1f)
                .fillMaxWidth()
                .border(0.5.dp, MaterialTheme.colorScheme.outlineVariant, RoundedCornerShape(8.dp))
                .padding(12.dp)
                .verticalScroll(rememberScrollState())
        ) {
            if (response.isBlank() && !isLoading) {
                Text("Response will appear here",
                     style = MaterialTheme.typography.bodySmall,
                     color = MaterialTheme.colorScheme.onSurfaceVariant)
            } else {
                Text(response,
                     style      = MaterialTheme.typography.bodySmall,
                     fontFamily = FontFamily.Monospace)
            }
        }

        errorMessage?.let { err ->
            Text(err, style = MaterialTheme.typography.bodySmall,
                 color = MaterialTheme.colorScheme.error)
        }

        if (ttftMs >= 0) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(12.dp)
            ) {
                MetricChip("TTFT",   "${ttftMs.toLong()}ms")
                MetricChip("Total",  "${totalMs.toLong()}ms")
                MetricChip("Tokens", "$tokenCount")
                MetricChip("Tok/s",  "%.1f".format(tokensPerSec))
            }
        }

        // Attachment toggles
        Row(
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalAlignment     = Alignment.CenterVertically
        ) {
            FilterChip(
                selected  = hasImage,
                onClick   = { hasImage = !hasImage },
                label     = { Text("Image") },
                enabled   = !isLoading && !isEmulator,
                leadingIcon = {
                    Text(if (hasImage) "📷" else "🖼️",
                         style = MaterialTheme.typography.bodySmall)
                }
            )
            FilterChip(
                selected  = hasAudio,
                onClick   = { hasAudio = !hasAudio },
                label     = { Text("Audio") },
                enabled   = !isLoading,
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

        OutlinedTextField(
            value         = prompt,
            onValueChange = { prompt = it },
            label         = { Text("Prompt") },
            modifier      = Modifier.fillMaxWidth(),
            minLines      = 2,
            maxLines      = 4,
            enabled       = !isLoading && !engineLoading
        )

        Button(
            onClick = {
                val engine = EngineHolder.get(engineKey)
                if (engine == null) {
                    errorMessage = "Engine not loaded. Wait for model to finish loading."
                    return@Button
                }
                errorMessage  = null
                isLoading     = true
                response      = ""
                ttftMs        = -1.0
                tokenCount    = 0
                tokensPerSec  = 0.0

                // Build parts: image → audio → text
                val parts = mutableListOf<ContentPart>()
                if (hasImage) {
                    val bytes = app.assets.open("datasets/fixtures/images/sample_image.jpg").readBytes()
                    parts.add(ContentPart(ContentPartType.IMAGE, emptyMap()).also { it.imageBytes = bytes.toList() })
                }
                if (hasAudio) {
                    val bytes = app.assets.open("datasets/fixtures/audio/sample_audio.wav").readBytes()
                    parts.add(ContentPart(ContentPartType.AUDIO, emptyMap()).also { it.audioBytes = bytes.toList() })
                }
                parts.add(ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = prompt })

                val userMsg = ChatMessage(ChatRole.USER, parts, emptyList(), emptyMap())
                chatHistory.add(userMsg)

                val maxT = config.maxTokens
                val exec = ExecutionSettings(config.temperature, maxT, 1.0f, emptyList(), 1, emptyList())
                val snapshot = chatHistory.toList()

                scope.launch(Dispatchers.IO) {
                    try {
                        var firstChunkNs = -1L
                        val t0 = SystemClock.elapsedRealtimeNanos()

                        if (streaming) {
                            val latch = CountDownLatch(1)
                            var err: String? = null
                            engine.runCompletionStreaming(snapshot, exec, object : StreamingListener {
                                override fun onChunk(chunk: StreamChunk) {
                                    val nowNs = SystemClock.elapsedRealtimeNanos()
                                    if (firstChunkNs < 0) firstChunkNs = nowNs - t0
                                    val text = chunk.text
                                    scope.launch(Dispatchers.Main) {
                                        response += text
                                        tokenCount++
                                        if (firstChunkNs >= 0) ttftMs = firstChunkNs / 1_000_000.0
                                    }
                                }
                                override fun onComplete(usage: TokenUsage?) { latch.countDown() }
                                override fun onError(message: String) { err = message; latch.countDown() }
                            })
                            latch.await()
                            if (err != null) throw RuntimeException(err)
                            val ms = (SystemClock.elapsedRealtimeNanos() - t0) / 1_000_000.0
                            withContext(Dispatchers.Main) {
                                totalMs      = ms
                                val dec      = ms - ttftMs
                                tokensPerSec = if (dec > 0) tokenCount * 1000.0 / dec else 0.0
                                isLoading    = false
                            }
                        } else {
                            val result = engine.runCompletion(snapshot, exec)
                            val ms     = (SystemClock.elapsedRealtimeNanos() - t0) / 1_000_000.0
                            withContext(Dispatchers.Main) {
                                response     = result.text
                                ttftMs       = ms
                                totalMs      = ms
                                tokenCount   = result.text.split(" ").size
                                tokensPerSec = 0.0
                                isLoading    = false
                            }
                        }

                        val assistPart = ContentPart(ContentPartType.TEXT, emptyMap())
                            .also { it.text = response.trim() }
                        chatHistory.add(ChatMessage(ChatRole.ASSISTANT, listOf(assistPart), emptyList(), emptyMap()))

                    } catch (e: Exception) {
                        withContext(Dispatchers.Main) {
                            errorMessage = "Error: ${e.message}"
                            isLoading    = false
                        }
                    }
                }
            },
            enabled  = prompt.isNotBlank() && !isLoading && !engineLoading,
            modifier = Modifier.fillMaxWidth()
        ) {
            if (isLoading) {
                CircularProgressIndicator(modifier = Modifier.size(16.dp), strokeWidth = 2.dp)
                Spacer(Modifier.width(8.dp))
            }
            Text(if (isLoading) "Generating…" else "Send")
        }

        TextButton(
            onClick  = { resetConversation() },
            modifier = Modifier.fillMaxWidth(),
            enabled  = !isLoading
        ) { Text("Clear / New conversation") }
    }
}

@Composable
private fun MetricChip(label: String, value: String) {
    Column(
        horizontalAlignment = Alignment.CenterHorizontally,
        modifier = Modifier
            .border(0.5.dp, MaterialTheme.colorScheme.outlineVariant, RoundedCornerShape(6.dp))
            .padding(horizontal = 8.dp, vertical = 4.dp)
    ) {
        Text(label,
             style = MaterialTheme.typography.labelSmall,
             color = MaterialTheme.colorScheme.onSurfaceVariant)
        Text(value,
             style      = MaterialTheme.typography.bodySmall,
             fontFamily = FontFamily.Monospace,
             fontWeight = FontWeight.Medium)
    }
}
