package com.cortexswarm.cortexkernel.demo.ui

import android.Manifest
import android.content.pm.PackageManager
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Mic
import androidx.compose.material.icons.filled.Stop
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.ui.res.painterResource
import com.cortexswarm.cortexkernel.demo.R
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.livedata.observeAsState
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import androidx.lifecycle.viewmodel.compose.viewModel
import com.cortexswarm.cortexkernel.demo.ui.chat.ChatLine
import com.cortexswarm.cortexkernel.demo.ui.chat.ChatViewModel

private val green = Color(0xFF639922)
private val orange = Color(0xFFEF9F27)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun ChatScreen(modifier: Modifier = Modifier) {
    val vm: ChatViewModel = viewModel()
    val chatLines by vm.lines.observeAsState(emptyList())
    val status by vm.status.observeAsState("")
    val busy by vm.isBusy.observeAsState(false)
    val toolsEnabled by vm.toolsEnabled.observeAsState(true)
    val isRecording by vm.isRecording.observeAsState(false)
    var input by remember { mutableStateOf("") }
    var isFieldFocused by remember { mutableStateOf(false) }
    val context = LocalContext.current

    val micPermissionLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.RequestPermission()
    ) { granted -> if (granted) vm.startRecording() }

    LaunchedEffect(Unit) { vm.refreshModelStatus() }

    Scaffold(
        modifier = modifier,
        topBar = {
            TopAppBar(
                title = { Text("Chat") },
                navigationIcon = {
                    Icon(
                        painter = painterResource(R.drawable.ic_logo_cortexswarm),
                        contentDescription = null,
                        modifier = Modifier.size(32.dp).padding(start = 12.dp),
                        tint = MaterialTheme.colorScheme.primary
                    )
                },
                actions = {
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        modifier = Modifier.padding(end = 8.dp)
                    ) {
                        Text(
                            "Tools",
                            style = MaterialTheme.typography.bodyMedium,
                            color = if (toolsEnabled) MaterialTheme.colorScheme.primary
                                    else MaterialTheme.colorScheme.onSurfaceVariant
                        )
                        Spacer(Modifier.width(6.dp))
                        Switch(
                            checked = toolsEnabled,
                            onCheckedChange = { vm.setToolsEnabled(it) },
                            enabled = !busy
                        )
                    }
                }
            )
        }
    ) { padding ->
        Column(
            modifier = Modifier
                .padding(padding)
                .padding(horizontal = 16.dp, vertical = 8.dp)
                .fillMaxSize()
        ) {
            val listState = rememberLazyListState()
            LaunchedEffect(chatLines.size) {
                if (chatLines.isNotEmpty()) listState.animateScrollToItem(chatLines.size - 1)
            }

            LazyColumn(
                state = listState,
                modifier = Modifier.weight(1f).fillMaxWidth(),
                verticalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                items(chatLines) { line -> ChatBubble(line) }
            }

            Spacer(Modifier.height(4.dp))
            Text(
                text = status,
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.outline
            )
            Spacer(Modifier.height(8.dp))

            Row(verticalAlignment = Alignment.Bottom) {
                OutlinedTextField(
                    value = input,
                    onValueChange = { input = it },
                    modifier = Modifier
                        .weight(1f)
                        .onFocusChanged { isFieldFocused = it.isFocused },
                    placeholder = {
                        Text(if (toolsEnabled) "Ask about weather…" else "Ask anything…")
                    },
                    enabled = !busy && !isRecording,
                    maxLines = 4
                )
                Spacer(Modifier.width(8.dp))

                if (isFieldFocused || input.isNotBlank()) {
                    Button(
                        onClick = {
                            vm.sendUserMessage(input.trim())
                            input = ""
                        },
                        enabled = !busy && input.isNotBlank()
                    ) {
                        Text(if (busy) "…" else "Send")
                    }
                } else {
                    IconButton(
                        onClick = {
                            if (isRecording) {
                                vm.stopRecordingAndSend()
                            } else {
                                if (ContextCompat.checkSelfPermission(
                                        context, Manifest.permission.RECORD_AUDIO
                                    ) == PackageManager.PERMISSION_GRANTED
                                ) {
                                    vm.startRecording()
                                } else {
                                    micPermissionLauncher.launch(Manifest.permission.RECORD_AUDIO)
                                }
                            }
                        },
                        enabled = !busy
                    ) {
                        Icon(
                            imageVector = if (isRecording) Icons.Default.Stop else Icons.Default.Mic,
                            contentDescription = if (isRecording) "Stop recording" else "Record audio",
                            modifier = Modifier.size(28.dp),
                            tint = if (isRecording) MaterialTheme.colorScheme.error
                                   else MaterialTheme.colorScheme.primary
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun ChatBubble(line: ChatLine) {
    val bodyStyle = MaterialTheme.typography.bodyLarge
    when (line.tag) {
        "user" -> Row(modifier = Modifier.fillMaxWidth()) {
            Spacer(Modifier.weight(1f))
            Surface(
                shape = RoundedCornerShape(12.dp),
                color = MaterialTheme.colorScheme.primaryContainer
            ) {
                Text(
                    line.text,
                    modifier = Modifier.padding(horizontal = 12.dp, vertical = 8.dp),
                    style = bodyStyle
                )
            }
        }
        "assistant" -> Row(modifier = Modifier.fillMaxWidth()) {
            Surface(
                shape = RoundedCornerShape(12.dp),
                color = MaterialTheme.colorScheme.surfaceVariant
            ) {
                MarkdownBlock(
                    text = line.text,
                    baseStyle = bodyStyle,
                    modifier = Modifier.padding(horizontal = 12.dp, vertical = 8.dp)
                )
            }
            Spacer(Modifier.weight(1f))
        }
        "tool_call" -> Text(
            "→ Calling ${line.text}",
            style = MaterialTheme.typography.bodySmall,
            color = orange,
            modifier = Modifier.padding(start = 4.dp)
        )
        "tool_result" -> Text(
            "← Result: ${line.text}",
            style = MaterialTheme.typography.bodySmall,
            color = green,
            modifier = Modifier.padding(start = 4.dp)
        )
        else -> Text(
            "Error: ${line.text}",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.error,
            modifier = Modifier.padding(start = 4.dp)
        )
    }
}

// ── Markdown rendering ────────────────────────────────────────────────────────

@Composable
private fun MarkdownBlock(text: String, baseStyle: TextStyle, modifier: Modifier = Modifier) {
    val segments = remember(text) { parseMarkdownSegments(text) }
    Column(modifier = modifier, verticalArrangement = Arrangement.spacedBy(2.dp)) {
        for ((isCode, content) in segments) {
            if (isCode) {
                Surface(
                    shape = RoundedCornerShape(4.dp),
                    color = MaterialTheme.colorScheme.surface.copy(alpha = 0.6f)
                ) {
                    Text(
                        content,
                        fontFamily = FontFamily.Monospace,
                        style = baseStyle.copy(fontSize = baseStyle.fontSize * 0.88f),
                        modifier = Modifier.padding(8.dp).fillMaxWidth()
                    )
                }
            } else {
                for (line in content.lines()) {
                    when {
                        line.startsWith("### ") ->
                            Text(inlineAnnotated(line.drop(4)), style = MaterialTheme.typography.titleMedium)
                        line.startsWith("## ") ->
                            Text(inlineAnnotated(line.drop(3)), style = MaterialTheme.typography.titleLarge)
                        line.startsWith("# ") ->
                            Text(inlineAnnotated(line.drop(2)), style = MaterialTheme.typography.headlineSmall)
                        line.startsWith("- ") || line.startsWith("* ") ->
                            Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                                Text("•", style = baseStyle)
                                Text(inlineAnnotated(line.drop(2)), style = baseStyle)
                            }
                        line.matches(Regex("^\\d+\\. .*")) ->
                            Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                                val dot = line.indexOf(". ")
                                Text("${line.substring(0, dot + 1)}", style = baseStyle)
                                Text(inlineAnnotated(line.drop(dot + 2)), style = baseStyle)
                            }
                        line.startsWith("> ") ->
                            Text(
                                inlineAnnotated(line.drop(2)),
                                style = baseStyle,
                                color = MaterialTheme.colorScheme.outline,
                                modifier = Modifier.padding(start = 8.dp)
                            )
                        line.isEmpty() -> Spacer(Modifier.height(4.dp))
                        else -> Text(inlineAnnotated(line), style = baseStyle)
                    }
                }
            }
        }
    }
}

private val inlineRegex = Regex("\\*\\*(.+?)\\*\\*|\\*(.+?)\\*|`(.+?)`")

private fun inlineAnnotated(raw: String) = buildAnnotatedString {
    var last = 0
    inlineRegex.findAll(raw).forEach { m ->
        if (m.range.first > last) append(raw.substring(last, m.range.first))
        when {
            m.groupValues[1].isNotEmpty() ->
                withStyle(SpanStyle(fontWeight = FontWeight.Bold)) { append(m.groupValues[1]) }
            m.groupValues[2].isNotEmpty() ->
                withStyle(SpanStyle(fontStyle = FontStyle.Italic)) { append(m.groupValues[2]) }
            m.groupValues[3].isNotEmpty() ->
                withStyle(SpanStyle(fontFamily = FontFamily.Monospace, background = Color(0x22000000))) {
                    append(m.groupValues[3])
                }
        }
        last = m.range.last + 1
    }
    if (last < raw.length) append(raw.substring(last))
}

// Splits text around ``` code fences. Returns list of (isCodeBlock, content).
private fun parseMarkdownSegments(text: String): List<Pair<Boolean, String>> {
    val result = mutableListOf<Pair<Boolean, String>>()
    val fenceRegex = Regex("```[a-zA-Z]*\\n?")
    var remaining = text
    var inCode = false
    while (remaining.isNotEmpty()) {
        val m = fenceRegex.find(remaining)
        if (m == null) {
            result.add(Pair(inCode, remaining))
            break
        }
        val before = remaining.substring(0, m.range.first)
        if (before.isNotEmpty()) result.add(Pair(inCode, before))
        inCode = !inCode
        remaining = remaining.substring(m.range.last + 1)
    }
    return result
}
