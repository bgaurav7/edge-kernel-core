package io.github.bgaurav7.edgekernel.bench.ui

import android.graphics.BitmapFactory
import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.AddPhotoAlternate
import androidx.compose.material.icons.filled.Close
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.ui.res.painterResource
import io.github.bgaurav7.edgekernel.bench.R
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.TextButton
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.livedata.observeAsState
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import io.github.bgaurav7.edgekernel.bench.harness.ModelPathResolver
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.dp
import androidx.lifecycle.viewmodel.compose.viewModel
import io.github.bgaurav7.edgekernel.bench.ui.chat.ChatLine
import io.github.bgaurav7.edgekernel.bench.ui.chat.ChatViewModel
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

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
    val thinkingEnabled by vm.thinkingEnabled.observeAsState(false)
    val streamingText by vm.streamingText.observeAsState(null)
    val truncationNotice by vm.truncationNotice.observeAsState(null)
    val selectedModel by vm.selectedModelRel.collectAsState()
    var input by remember { mutableStateOf("") }
    var selectedImageUri by remember { mutableStateOf<Uri?>(null) }
    val context = LocalContext.current
    val models = remember(context) { ModelPathResolver.listModels(context) }

    // Decode thumbnail for the input preview area.
    var inputThumbnail by remember { mutableStateOf<ImageBitmap?>(null) }
    LaunchedEffect(selectedImageUri) {
        inputThumbnail = selectedImageUri?.let { uri ->
            withContext(Dispatchers.IO) {
                try {
                    context.contentResolver.openInputStream(uri)
                        ?.use { BitmapFactory.decodeStream(it)?.asImageBitmap() }
                } catch (_: Exception) { null }
            }
        }
    }

    val imagePickerLauncher = rememberLauncherForActivityResult(
        contract = ActivityResultContracts.GetContent()
    ) { uri: Uri? -> selectedImageUri = uri }

    LaunchedEffect(Unit) { vm.refreshModelStatus() }

    Scaffold(
        modifier = modifier,
        topBar = {
            TopAppBar(
                title = { Text("Chat") },
                navigationIcon = {
                    Icon(
                        painter = painterResource(R.drawable.ic_logo_edgekernel),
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
                            "Think",
                            style = MaterialTheme.typography.bodyMedium,
                            color = if (thinkingEnabled) MaterialTheme.colorScheme.tertiary
                                    else MaterialTheme.colorScheme.onSurfaceVariant
                        )
                        Spacer(Modifier.width(4.dp))
                        Switch(
                            checked = thinkingEnabled,
                            onCheckedChange = { vm.setThinkingEnabled(it) },
                            enabled = !busy
                        )
                        Spacer(Modifier.width(10.dp))
                        Text(
                            "Tools",
                            style = MaterialTheme.typography.bodyMedium,
                            color = if (toolsEnabled) MaterialTheme.colorScheme.primary
                                    else MaterialTheme.colorScheme.onSurfaceVariant
                        )
                        Spacer(Modifier.width(4.dp))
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
            // Model selector
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(
                    "Model:",
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.outline
                )
                Spacer(Modifier.width(4.dp))
                var modelMenuExpanded by remember { mutableStateOf(false) }
                Box {
                    TextButton(onClick = { modelMenuExpanded = true }, enabled = !busy) {
                        Text(
                            selectedModel.substringAfterLast("/").removeSuffix(".litertlm"),
                            style = MaterialTheme.typography.bodySmall
                        )
                    }
                    DropdownMenu(
                        expanded = modelMenuExpanded,
                        onDismissRequest = { modelMenuExpanded = false }
                    ) {
                        models.forEach { m ->
                            DropdownMenuItem(
                                text = { Text(m.substringAfterLast("/"), style = MaterialTheme.typography.bodySmall) },
                                onClick = { vm.setModel(m); modelMenuExpanded = false }
                            )
                        }
                    }
                }
            }

            val listState = rememberLazyListState()

            LaunchedEffect(chatLines.size, streamingText != null) {
                val itemCount = chatLines.size + if (streamingText != null) 1 else 0
                if (itemCount > 0) listState.animateScrollToItem(itemCount - 1)
            }

            LazyColumn(
                state = listState,
                modifier = Modifier.weight(1f).fillMaxWidth(),
                verticalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                items(chatLines) { line -> ChatBubble(line) }

                streamingText?.let { text ->
                    item(key = "streaming") {
                        ChatBubble(ChatLine(tag = "assistant", text = "$text▌"))
                    }
                }
            }

            Spacer(Modifier.height(4.dp))

            Text(
                text = status,
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.outline
            )

            Spacer(Modifier.height(8.dp))

            truncationNotice?.let { notice ->
                Text(
                    text = notice,
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.tertiary,
                    modifier = Modifier.padding(bottom = 4.dp)
                )
            }

            // Thumbnail preview with dismiss button.
            inputThumbnail?.let { bmp ->
                Box(modifier = Modifier.padding(bottom = 6.dp)) {
                    Image(
                        bitmap = bmp,
                        contentDescription = "Attached image",
                        modifier = Modifier
                            .heightIn(max = 90.dp)
                            .widthIn(max = 120.dp)
                            .clip(RoundedCornerShape(8.dp)),
                        contentScale = ContentScale.Crop
                    )
                    IconButton(
                        onClick = { selectedImageUri = null },
                        modifier = Modifier
                            .size(22.dp)
                            .align(Alignment.TopEnd)
                    ) {
                        Icon(
                            Icons.Default.Close,
                            contentDescription = "Remove image",
                            modifier = Modifier.size(14.dp),
                            tint = MaterialTheme.colorScheme.onSurface
                        )
                    }
                }
            }

            Row(verticalAlignment = Alignment.Bottom) {
                IconButton(
                    onClick = { imagePickerLauncher.launch("image/*") },
                    enabled = !busy
                ) {
                    Icon(
                        Icons.Default.AddPhotoAlternate,
                        contentDescription = "Attach image",
                        tint = if (selectedImageUri != null) MaterialTheme.colorScheme.primary
                               else MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }

                OutlinedTextField(
                    value = input,
                    onValueChange = { input = it },
                    modifier = Modifier.weight(1f),
                    placeholder = {
                        Text(if (toolsEnabled) "Ask about weather…" else "Ask anything…")
                    },
                    enabled = !busy,
                    maxLines = 4
                )
                Spacer(Modifier.width(8.dp))

                if (busy) {
                    Button(onClick = { vm.stopGeneration() }) {
                        Text("Stop")
                    }
                } else {
                    Button(
                        onClick = {
                            val uri = selectedImageUri
                            vm.sendUserMessage(input.trim(), uri)
                            input = ""
                            selectedImageUri = null
                        },
                        enabled = input.isNotBlank() || selectedImageUri != null
                    ) {
                        Text("Send")
                    }
                }
            }
        }
    }
}

@Composable
private fun ChatBubble(line: ChatLine) {
    val bodyStyle = MaterialTheme.typography.bodyLarge
    val context = LocalContext.current
    when (line.tag) {
        "user" -> {
            val imageBitmap by produceState<ImageBitmap?>(null, line.imageUri) {
                if (line.imageUri != null) {
                    value = withContext(Dispatchers.IO) {
                        try {
                            context.contentResolver.openInputStream(line.imageUri)
                                ?.use { BitmapFactory.decodeStream(it)?.asImageBitmap() }
                        } catch (_: Exception) { null }
                    }
                }
            }
            Row(modifier = Modifier.fillMaxWidth()) {
                Spacer(Modifier.weight(1f))
                Surface(
                    shape = RoundedCornerShape(12.dp),
                    color = MaterialTheme.colorScheme.primaryContainer
                ) {
                    Column(
                        modifier = Modifier.padding(horizontal = 12.dp, vertical = 8.dp),
                        horizontalAlignment = Alignment.End
                    ) {
                        imageBitmap?.let { bmp ->
                            Image(
                                bitmap = bmp,
                                contentDescription = null,
                                modifier = Modifier
                                    .widthIn(max = 220.dp)
                                    .heightIn(max = 160.dp)
                                    .clip(RoundedCornerShape(8.dp)),
                                contentScale = ContentScale.Crop
                            )
                            if (line.text.isNotEmpty()) Spacer(Modifier.height(4.dp))
                        }
                        if (line.text.isNotEmpty()) {
                            Text(line.text, style = bodyStyle)
                        }
                    }
                }
            }
        }
        "assistant" -> Column(modifier = Modifier.fillMaxWidth()) {
            Row {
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
            if (line.metrics.isNotEmpty()) {
                Text(
                    text = line.metrics,
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.outline,
                    fontFamily = FontFamily.Monospace,
                    modifier = Modifier.padding(start = 4.dp, top = 2.dp)
                )
            }
        }
        "thinking" -> {
            var expanded by remember { mutableStateOf(false) }
            Surface(
                shape = RoundedCornerShape(8.dp),
                color = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f),
                modifier = Modifier.fillMaxWidth(0.95f)
            ) {
                Column(modifier = Modifier.padding(horizontal = 10.dp, vertical = 6.dp)) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.SpaceBetween,
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Text(
                            "Thinking…",
                            style = MaterialTheme.typography.labelSmall,
                            color = MaterialTheme.colorScheme.tertiary,
                            fontStyle = FontStyle.Italic
                        )
                        IconButton(
                            onClick = { expanded = !expanded },
                            modifier = Modifier.size(20.dp)
                        ) {
                            Text(
                                if (expanded) "▲" else "▼",
                                style = MaterialTheme.typography.labelSmall,
                                color = MaterialTheme.colorScheme.tertiary
                            )
                        }
                    }
                    if (expanded) {
                        Spacer(Modifier.height(4.dp))
                        Text(
                            line.text,
                            style = MaterialTheme.typography.bodySmall.copy(fontStyle = FontStyle.Italic),
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                    }
                }
            }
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
