package com.cortexswarm.cortexkernel.demo.ui

import android.content.Intent
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.Composable
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.core.content.FileProvider
import com.cortexswarm.cortexkernel.demo.harness.FlowReport
import com.cortexswarm.cortexkernel.demo.harness.ResolvedConfig
import com.cortexswarm.cortexkernel.demo.harness.StepResult
import java.io.File

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun ReportScreen(report: FlowReport, config: ResolvedConfig, onBack: () -> Unit = {}) {
    val context = LocalContext.current

    Scaffold(
        topBar = {
            TopAppBar(
                title = {
                    Column {
                        Text("Run results", style = MaterialTheme.typography.titleMedium)
                        Text("${report.results.size} steps · ${config.model}",
                             style = MaterialTheme.typography.bodySmall,
                             color = MaterialTheme.colorScheme.onSurfaceVariant)
                    }
                },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                }
            )
        },
        bottomBar = {
            Box(modifier = Modifier.fillMaxWidth().padding(16.dp)) {
                Button(
                    onClick = {
                        val file = File(context.getExternalFilesDir(null), "ctrf-report.json")
                        if (file.exists()) {
                            val uri = FileProvider.getUriForFile(
                                context, "${context.packageName}.fileprovider", file)
                            val intent = Intent(Intent.ACTION_SEND).apply {
                                type = "application/json"
                                putExtra(Intent.EXTRA_STREAM, uri)
                                addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
                            }
                            context.startActivity(Intent.createChooser(intent, "Export report"))
                        }
                    },
                    modifier = Modifier.fillMaxWidth()
                ) { Text("Export JSON") }
            }
        }
    ) { padding ->
        LazyColumn(
            modifier = Modifier.padding(padding),
            contentPadding = PaddingValues(horizontal = 16.dp, vertical = 12.dp)
        ) {
            item {
                val passed = report.results.count { it.passed }
                val failed = report.results.count { !it.passed }
                val elapsed = (report.stopMs - report.startMs) / 1000.0
                Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        SummaryChip("$passed passed", Color(0xFF639922))
                        SummaryChip("$failed failed", Color(0xFFE24B4A))
                        SummaryChip("${report.results.size} total", Color.Gray)
                    }
                    Text("Elapsed ${"%.1f".format(elapsed)}s",
                         style = MaterialTheme.typography.bodySmall,
                         color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
                Spacer(Modifier.height(12.dp))
            }

            val grouped = report.results.groupBy { it.stepType.substringBefore('.') }
            grouped.forEach { (suite, results) ->
                item {
                    Text(suite, style = MaterialTheme.typography.labelMedium,
                         fontWeight = FontWeight.Medium,
                         modifier = Modifier.padding(vertical = 6.dp))
                }
                items(results) { result -> ReportRow(result) }
                item { Spacer(Modifier.height(8.dp)) }
            }
        }
    }
}

@Composable
fun ReportRow(result: StepResult) {
    val passColor = if (result.passed) Color(0xFF639922) else Color(0xFFE24B4A)
    Column(modifier = Modifier.fillMaxWidth().padding(vertical = 3.dp)) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Row(verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                Box(modifier = Modifier.size(7.dp).background(passColor, CircleShape))
                Text(result.stepName, style = MaterialTheme.typography.bodySmall)
            }
            Text("${result.durationMs.toLong()}ms",
                 style = MaterialTheme.typography.bodySmall,
                 fontFamily = FontFamily.Monospace,
                 color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
        result.error?.let { err ->
            Text(err, style = MaterialTheme.typography.bodySmall,
                 color = MaterialTheme.colorScheme.error,
                 modifier = Modifier.padding(start = 13.dp, top = 1.dp))
        }
    }
}
