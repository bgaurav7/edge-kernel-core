package com.cortexswarm.cortexkernel.demo.ui

import android.Manifest
import android.content.pm.PackageManager
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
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
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import androidx.lifecycle.viewmodel.compose.viewModel
import com.cortexswarm.cortexkernel.demo.ui.chat.ChatViewModel

private val green = Color(0xFF639922)
private val orange = Color(0xFFEF9F27)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun ChatScreen(modifier: Modifier = Modifier) {
    val vm: ChatViewModel = viewModel()
    val transcript by vm.transcript.observeAsState("")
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
                .padding(horizontal = 16.dp, vertical = 12.dp)
                .fillMaxSize()
        ) {
            val lines = transcript.lines().filter { it.isNotEmpty() }
            val listState = rememberLazyListState()
            LaunchedEffect(lines.size) {
                if (lines.isNotEmpty()) listState.animateScrollToItem(lines.size - 1)
            }

            LazyColumn(
                state = listState,
                modifier = Modifier.weight(1f).fillMaxWidth()
            ) {
                items(lines) { line ->
                    ChatTranscriptLine(line)
                    Spacer(Modifier.height(4.dp))
                }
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

                // Show Send when field is focused or has text; mic button otherwise.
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
private fun ChatTranscriptLine(line: String) {
    when {
        line.startsWith("You: ") -> {
            Row(modifier = Modifier.fillMaxWidth()) {
                Spacer(Modifier.weight(1f))
                Surface(
                    shape = RoundedCornerShape(6.dp),
                    color = MaterialTheme.colorScheme.primaryContainer
                ) {
                    Text(
                        line.removePrefix("You: "),
                        modifier = Modifier.padding(horizontal = 10.dp, vertical = 6.dp),
                        style = MaterialTheme.typography.bodyMedium
                    )
                }
            }
        }
        line.startsWith("Assistant: ") -> {
            Row(modifier = Modifier.fillMaxWidth()) {
                Surface(
                    shape = RoundedCornerShape(6.dp),
                    color = MaterialTheme.colorScheme.surfaceVariant
                ) {
                    Text(
                        line.removePrefix("Assistant: "),
                        modifier = Modifier.padding(horizontal = 10.dp, vertical = 6.dp),
                        style = MaterialTheme.typography.bodyMedium
                    )
                }
                Spacer(Modifier.weight(1f))
            }
        }
        line.startsWith("→ Calling ") -> {
            Text(
                line,
                style = MaterialTheme.typography.bodySmall,
                color = orange,
                modifier = Modifier.padding(start = 4.dp)
            )
        }
        line.startsWith("← Result: ") -> {
            Text(
                line,
                style = MaterialTheme.typography.bodySmall,
                color = green,
                modifier = Modifier.padding(start = 4.dp)
            )
        }
        else -> {
            Text(
                line,
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.error,
                modifier = Modifier.padding(start = 4.dp)
            )
        }
    }
}
