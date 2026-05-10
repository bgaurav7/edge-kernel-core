package com.cortexswarm.cortexkernel.bench.ui.tooluse

import android.util.Log
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.Checkbox
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmAccelerator
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmChatCompletion
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmHistoryOverflowPolicy
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmSettings
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatMessage
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatRole
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPart
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPartType
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ExecutionSettings
import com.cortexswarm.com.cortexswarm.cortexkernel.core.FinishReason
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ToolResult
import com.cortexswarm.cortexkernel.bench.harness.AppContextHolder
import com.cortexswarm.cortexkernel.bench.harness.ModelPathResolver
import com.cortexswarm.cortexkernel.bench.harness.ResolvedConfig
import com.cortexswarm.cortexkernel.bench.harness.tooluse.ToolCatalog
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

private const val TAG = "ToolUseScreen"

private data class TranscriptEntry(val tag: String, val text: String)

@Composable
fun ToolUseScreen(config: ResolvedConfig) {
    val scope  = rememberCoroutineScope()
    val app    = AppContextHolder.app

    var input          by remember { mutableStateOf("What is the weather in London?") }
    var isBusy         by remember { mutableStateOf(false) }
    var status         by remember { mutableStateOf("") }
    var useWeather     by remember { mutableStateOf(true) }
    var useTime        by remember { mutableStateOf(false) }
    val transcript     = remember { mutableStateListOf<TranscriptEntry>() }
    val chatHistory    = remember { mutableStateListOf<ChatMessage>() }
    var engineRef      by remember { mutableStateOf<LiteRtLmChatCompletion?>(null) }

    val scrollState = rememberScrollState()

    fun resolveModelPath(): String {
        val relativePath = config.model.takeIf { it != "default" }
            ?: "litertlm/gemma-4-E2B-it.litertlm"
        return ModelPathResolver.resolve(app, relativePath)
    }

    fun getOrCreateEngine(modelPath: String): LiteRtLmChatCompletion {
        val existing = engineRef
        if (existing != null) return existing
        val settings = LiteRtLmSettings(modelPath)
        settings.accelerator = LiteRtLmAccelerator.AUTO
        settings.waitTimeoutSeconds = 120
        settings.historyOverflowPolicy = LiteRtLmHistoryOverflowPolicy.ROLLING_WINDOW
        val engine = LiteRtLmChatCompletion(modelPath, settings)
        engineRef = engine
        return engine
    }

    fun sendMessage() {
        val text = input.trim()
        if (text.isEmpty()) return

        val selectedTools = buildList {
            if (useWeather) add("get_weather")
            if (useTime)    add("get_time")
        }
        if (selectedTools.isEmpty()) {
            status = "Select at least one tool"
            return
        }

        isBusy = true
        status = "Running on-device inference…"

        scope.launch(Dispatchers.IO) {
            try {
                val modelPath = resolveModelPath()
                val engine    = getOrCreateEngine(modelPath)

                // Ensure system message is prepended once
                if (chatHistory.isEmpty()) {
                    val sysPart = ContentPart(ContentPartType.TEXT, emptyMap()).also {
                        it.text = "You are a helpful assistant. Use the available tools when appropriate."
                    }
                    chatHistory.add(ChatMessage(ChatRole.SYSTEM, listOf(sysPart), emptyList(), emptyMap()))
                }

                val userPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = text }
                val userMsg  = ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap())
                chatHistory.add(userMsg)

                withContext(Dispatchers.Main) {
                    transcript.add(TranscriptEntry("user", text))
                }

                val tools = ToolCatalog.toolsFor(selectedTools)
                val exec  = ExecutionSettings(0.2f, 512, 0.95f, emptyList(), 1, tools)

                var done       = false
                var iterations = 0
                val maxIter    = 5

                while (!done && iterations < maxIter) {
                    iterations++

                    val result = engine.runCompletion(chatHistory.toList(), exec)

                    if (result.finishReason != FinishReason.TOOL_CALL || result.toolCalls.isEmpty()) {
                        val answer = result.text.trim().ifEmpty { "(empty response)" }
                        val assistPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = answer }
                        chatHistory.add(ChatMessage(ChatRole.ASSISTANT, listOf(assistPart), emptyList(), emptyMap()))

                        withContext(Dispatchers.Main) {
                            transcript.add(TranscriptEntry("assistant", answer))
                        }
                        done = true
                    } else {
                        val emptyPart = ContentPart(ContentPartType.TEXT, emptyMap())
                        chatHistory.add(
                            ChatMessage(ChatRole.ASSISTANT, listOf(emptyPart), emptyList(), result.metadata)
                        )

                        for (call in result.toolCalls) {
                            val callDesc = "${call.name}(${call.arguments.entries
                                .joinToString(", ") { "${it.key}=${it.value}" }})"
                            withContext(Dispatchers.Main) {
                                transcript.add(TranscriptEntry("tool_call", callDesc))
                            }

                            val resultJson = ToolCatalog.fakeResult(call.name, call.arguments)
                            withContext(Dispatchers.Main) {
                                transcript.add(TranscriptEntry("tool_result", resultJson))
                            }

                            val resPart   = ContentPart(ContentPartType.TEXT, emptyMap())
                            val toolResult = ToolResult(call.id, call.name, resultJson, false)
                            chatHistory.add(
                                ChatMessage(ChatRole.TOOL, listOf(resPart), listOf(toolResult), emptyMap())
                            )
                        }
                    }
                }

                if (!done) {
                    withContext(Dispatchers.Main) {
                        transcript.add(TranscriptEntry("error", "Max tool iterations reached"))
                    }
                }
            } catch (e: Throwable) {
                Log.e(TAG, "Tool use failed", e)
                withContext(Dispatchers.Main) {
                    transcript.add(TranscriptEntry("error", e.message ?: "Unknown error"))
                }
            } finally {
                withContext(Dispatchers.Main) {
                    isBusy = false
                    status = if (isBusy) "Running…" else "Ready"
                }
            }
        }
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        // Tool selector
        Text("Tools", style = MaterialTheme.typography.labelMedium)
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(16.dp)
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Checkbox(checked = useWeather, onCheckedChange = { useWeather = it }, enabled = !isBusy)
                Text("get_weather", style = MaterialTheme.typography.bodySmall)
            }
            Row(verticalAlignment = Alignment.CenterVertically) {
                Checkbox(checked = useTime, onCheckedChange = { useTime = it }, enabled = !isBusy)
                Text("get_time", style = MaterialTheme.typography.bodySmall)
            }
        }

        HorizontalDivider()

        // Transcript
        Column(
            modifier = Modifier
                .weight(1f)
                .fillMaxWidth()
                .border(0.5.dp, MaterialTheme.colorScheme.outlineVariant, RoundedCornerShape(8.dp))
                .padding(10.dp)
                .verticalScroll(scrollState),
            verticalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            if (transcript.isEmpty()) {
                Text(
                    "No messages yet. Type a message and tap Send.",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            } else {
                transcript.forEach { entry ->
                    ToolLine(entry)
                }
            }
        }

        // Status
        if (status.isNotEmpty()) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                if (isBusy) {
                    CircularProgressIndicator(modifier = Modifier.size(14.dp), strokeWidth = 2.dp)
                }
                Text(
                    status,
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }
        }

        // Input row
        Row(
            verticalAlignment = Alignment.Bottom,
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            OutlinedTextField(
                value         = input,
                onValueChange = { input = it },
                modifier      = Modifier.weight(1f),
                label         = { Text("Message") },
                placeholder   = { Text("Ask about weather or time…") },
                enabled       = !isBusy,
                maxLines      = 4
            )
            Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                Button(
                    onClick  = { sendMessage() },
                    enabled  = !isBusy && input.isNotBlank()
                ) {
                    Text(if (isBusy) "…" else "Send")
                }
                OutlinedButton(
                    onClick = {
                        transcript.clear()
                        chatHistory.clear()
                        status = ""
                    },
                    enabled = !isBusy
                ) {
                    Text("Clear")
                }
            }
        }
    }
}

@Composable
private fun ToolLine(entry: TranscriptEntry) {
    val (label, color) = when (entry.tag) {
        "user"        -> "You" to Color(0xFF1565C0)
        "assistant"   -> "AI" to Color(0xFF2E7D32)
        "tool_call"   -> "Call" to Color(0xFFE65100)
        "tool_result" -> "Result" to Color(0xFFF57F17)
        else          -> "Error" to MaterialTheme.colorScheme.error
    }
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.Top,
        horizontalArrangement = Arrangement.spacedBy(6.dp)
    ) {
        Text(
            text  = "[$label]",
            style = MaterialTheme.typography.labelSmall,
            color = color,
            modifier = Modifier.width(48.dp)
        )
        Text(
            text     = entry.text,
            style    = MaterialTheme.typography.bodySmall,
            fontFamily = if (entry.tag == "tool_call" || entry.tag == "tool_result")
                FontFamily.Monospace else FontFamily.Default,
            color    = MaterialTheme.colorScheme.onSurface,
            modifier = Modifier.weight(1f)
        )
    }
}
