package io.github.bgaurav7.edgekernel.bench.ui

import android.content.Intent
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.filled.ChevronRight
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.ExpandLess
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material3.*
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.viewmodel.compose.viewModel
import java.io.File

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun ReportScreen(onBack: () -> Unit = {}) {
    val vm: ReportViewModel = viewModel()
    val state by vm.state.collectAsStateWithLifecycle()
    val context = LocalContext.current
    var expandedEntries by remember { mutableStateOf(setOf<String>()) }
    var showSettings by remember { mutableStateOf(false) }
    var fileToDelete by remember { mutableStateOf<File?>(null) }

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("Run results", style = MaterialTheme.typography.titleMedium) },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                },
                actions = {
                    IconButton(onClick = { showSettings = true }) {
                        Icon(Icons.Default.Settings, contentDescription = "Settings")
                    }
                }
            )
        },
        bottomBar = {
            Box(modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 16.dp, vertical = 12.dp)) {
                Button(
                    onClick = { vm.export(context) },
                    enabled = state.currentFile != null,
                    modifier = Modifier.fillMaxWidth()
                ) { Text("Export JSON") }
            }
        }
    ) { padding ->
        if (state.loading) {
            Box(Modifier.fillMaxSize().padding(padding), contentAlignment = Alignment.Center) {
                CircularProgressIndicator()
            }
            return@Scaffold
        }

        LazyColumn(
            modifier = Modifier.padding(padding),
            contentPadding = PaddingValues(horizontal = 16.dp, vertical = 12.dp)
        ) {
            if (state.entries.isEmpty()) {
                item {
                    state.error?.let { err ->
                        Text(err, color = MaterialTheme.colorScheme.error,
                             style = MaterialTheme.typography.bodySmall,
                             modifier = Modifier.padding(vertical = 8.dp))
                    } ?: Text("No report found.",
                              color = MaterialTheme.colorScheme.onSurfaceVariant,
                              modifier = Modifier.padding(32.dp))
                }
            } else {
                // Summary
                item {
                    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            SummaryChip("${state.passed} passed", Color(0xFF639922))
                            SummaryChip("${state.failed} failed", Color(0xFFE24B4A))
                            SummaryChip("${state.entries.size} total", Color.Gray)
                        }
                        Text("Elapsed ${"%.1f".format(state.elapsedMs / 1000.0)}s",
                             style = MaterialTheme.typography.bodySmall,
                             color = MaterialTheme.colorScheme.onSurfaceVariant)
                    }
                    Spacer(Modifier.height(12.dp))
                }

                // Results grouped by suite
                val grouped = state.entries.groupBy { it.suite }
                grouped.forEach { (suite, entries) ->
                    item {
                        Text(suite, style = MaterialTheme.typography.labelMedium,
                             fontWeight = FontWeight.Medium,
                             modifier = Modifier.padding(vertical = 6.dp))
                    }
                    itemsIndexed(entries, key = { i, e -> "${e.name}_$i" }) { _, entry ->
                        ReportEntryRow(
                            entry = entry,
                            expanded = entry.name in expandedEntries,
                            onToggle = {
                                expandedEntries = if (entry.name in expandedEntries)
                                    expandedEntries - entry.name
                                else
                                    expandedEntries + entry.name
                            }
                        )
                    }
                    item { Spacer(Modifier.height(8.dp)) }
                }
            }

            // Saved reports
            if (state.files.isNotEmpty()) {
                item {
                    HorizontalDivider(modifier = Modifier.padding(vertical = 8.dp))
                    Text("SAVED REPORTS",
                         style = MaterialTheme.typography.labelSmall,
                         color = MaterialTheme.colorScheme.onSurfaceVariant,
                         modifier = Modifier.padding(bottom = 4.dp))
                }
                items(state.files, key = { it.name }) { file ->
                    ReportFileRow(
                        file = file,
                        isActive = file == state.currentFile,
                        onLoad = { vm.loadFile(file) },
                        onDelete = { fileToDelete = file }
                    )
                }
            }
        }
    }

    if (showSettings) {
        AlertDialog(
            onDismissRequest = { showSettings = false },
            title = { Text("Report Settings") },
            text = {
                Column(verticalArrangement = Arrangement.spacedBy(16.dp)) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.SpaceBetween,
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Column(modifier = Modifier.weight(1f)) {
                            Text("Timestamped reports",
                                 style = MaterialTheme.typography.bodyMedium)
                            Text("Save each run as a separate file",
                                 style = MaterialTheme.typography.bodySmall,
                                 color = MaterialTheme.colorScheme.onSurfaceVariant)
                        }
                        Switch(
                            checked = state.timestampedReports,
                            onCheckedChange = { vm.setTimestamped(it) }
                        )
                    }
                    if (state.files.isNotEmpty()) {
                        TextButton(
                            onClick = { vm.deleteAll(); showSettings = false },
                            colors = ButtonDefaults.textButtonColors(
                                contentColor = MaterialTheme.colorScheme.error
                            ),
                            modifier = Modifier.fillMaxWidth()
                        ) { Text("Delete All Reports") }
                    }
                }
            },
            confirmButton = {
                TextButton(onClick = { showSettings = false }) { Text("Done") }
            }
        )
    }

    fileToDelete?.let { file ->
        AlertDialog(
            onDismissRequest = { fileToDelete = null },
            title = { Text("Delete report?") },
            text = { Text(file.name, style = MaterialTheme.typography.bodySmall,
                          fontFamily = FontFamily.Monospace) },
            confirmButton = {
                TextButton(onClick = { vm.deleteFile(file); fileToDelete = null },
                           colors = ButtonDefaults.textButtonColors(
                               contentColor = MaterialTheme.colorScheme.error
                           )) { Text("Delete") }
            },
            dismissButton = {
                TextButton(onClick = { fileToDelete = null }) { Text("Cancel") }
            }
        )
    }
}

@Composable
private fun ReportEntryRow(entry: ReportEntry, expanded: Boolean, onToggle: () -> Unit) {
    val passColor = if (entry.passed) Color(0xFF639922) else Color(0xFFE24B4A)
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .clickable { onToggle() }
            .padding(vertical = 3.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Row(verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(6.dp),
                modifier = Modifier.weight(1f)) {
                Box(modifier = Modifier.size(7.dp).background(passColor, CircleShape))
                Text(entry.stepLabel, style = MaterialTheme.typography.bodySmall)
            }
            Row(verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                Text("${entry.durationMs}ms",
                     style = MaterialTheme.typography.bodySmall,
                     fontFamily = FontFamily.Monospace,
                     color = MaterialTheme.colorScheme.onSurfaceVariant)
                Icon(
                    if (expanded) Icons.Default.ExpandLess else Icons.Default.ChevronRight,
                    null,
                    modifier = Modifier.size(14.dp),
                    tint = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }
        }
        entry.message?.let { err ->
            Text(err, style = MaterialTheme.typography.bodySmall,
                 color = MaterialTheme.colorScheme.error,
                 modifier = Modifier.padding(start = 13.dp, top = 1.dp))
        }
        AnimatedVisibility(visible = expanded) {
            val displayExtra = entry.extra.filterKeys { !it.startsWith("device_") }
            if (displayExtra.isNotEmpty()) {
                Column(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(start = 13.dp, top = 4.dp, end = 4.dp, bottom = 4.dp)
                        .background(
                            MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.4f),
                            RoundedCornerShape(4.dp)
                        )
                        .padding(8.dp),
                    verticalArrangement = Arrangement.spacedBy(2.dp)
                ) {
                    displayExtra.forEach { (k, v) ->
                        Row {
                            Text(k.uppercase(),
                                 style = MaterialTheme.typography.labelSmall,
                                 color = MaterialTheme.colorScheme.onSurfaceVariant,
                                 modifier = Modifier.width(90.dp))
                            Text(v, style = MaterialTheme.typography.bodySmall,
                                 fontFamily = FontFamily.Monospace)
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun ReportFileRow(
    file: File,
    isActive: Boolean,
    onLoad: () -> Unit,
    onDelete: () -> Unit
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(vertical = 4.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Column(modifier = Modifier
            .weight(1f)
            .clickable { onLoad() }) {
            Text(file.name,
                 style = MaterialTheme.typography.bodySmall,
                 fontFamily = FontFamily.Monospace,
                 fontWeight = if (isActive) FontWeight.SemiBold else FontWeight.Normal)
            Text("${file.length() / 1024} KB",
                 style = MaterialTheme.typography.labelSmall,
                 color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
        if (isActive) {
            Box(modifier = Modifier
                .size(7.dp)
                .background(Color(0xFF639922), CircleShape))
            Spacer(Modifier.width(8.dp))
        }
        IconButton(onClick = onDelete, modifier = Modifier.size(32.dp)) {
            Icon(Icons.Default.Delete, contentDescription = "Delete",
                 tint = MaterialTheme.colorScheme.error,
                 modifier = Modifier.size(16.dp))
        }
    }
}
