package com.cortexswarm.cortexkernel.demo.ui

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.foundation.background
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.filled.Cancel
import androidx.compose.material.icons.filled.CheckCircle
import androidx.compose.material3.*
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.cortexswarm.cortexkernel.demo.harness.Flow
import com.cortexswarm.cortexkernel.demo.harness.FlowReport
import com.cortexswarm.cortexkernel.demo.harness.ResolvedConfig
import com.cortexswarm.cortexkernel.demo.harness.StepResult

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun FlowStatusScreen(
    flows: List<Flow>,
    config: ResolvedConfig,
    onNavigateToReport: (FlowReport) -> Unit,
    onBack: () -> Unit = {},
    viewModel: FlowStatusViewModel = androidx.lifecycle.viewmodel.compose.viewModel(
        factory = FlowStatusViewModelFactory(flows, config,
            androidx.compose.ui.platform.LocalContext.current.applicationContext as android.app.Application)
    )
) {
    val state by viewModel.state.collectAsStateWithLifecycle()

    LaunchedEffect(state.complete) {
        if (state.complete && state.report != null) {
            onNavigateToReport(state.report!!)
        }
    }

    Scaffold(
        topBar = {
            TopAppBar(
                title = {
                    Column {
                        Text(state.flowName.ifEmpty { "Running…" },
                             style = MaterialTheme.typography.titleMedium)
                        Text(config.model, style = MaterialTheme.typography.bodySmall,
                             color = MaterialTheme.colorScheme.onSurfaceVariant)
                    }
                },
                navigationIcon = {
                    IconButton(onClick = onBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back")
                    }
                }
            )
        }
    ) { padding ->
        LazyColumn(
            modifier = Modifier.padding(padding),
            contentPadding = PaddingValues(16.dp),
            verticalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            item {
                val total = state.stepRows.size.toFloat()
                val done = state.stepRows.count {
                    it.status in listOf(StepRowState.StepStatus.PASSED, StepRowState.StepStatus.FAILED)
                }
                val progress = if (total > 0) done / total else 0f
                LinearProgressIndicator(progress = { progress }, modifier = Modifier.fillMaxWidth())
                Row(
                    modifier = Modifier.fillMaxWidth().padding(top = 4.dp),
                    horizontalArrangement = Arrangement.SpaceBetween
                ) {
                    Text("${(progress * 100).toInt()}%", style = MaterialTheme.typography.labelSmall)
                    Text("${state.elapsedMs / 1000.0}s", style = MaterialTheme.typography.labelSmall)
                }
                Spacer(Modifier.height(8.dp))
            }

            item {
                val passed = state.stepRows.count { it.status == StepRowState.StepStatus.PASSED }
                val failed = state.stepRows.count { it.status == StepRowState.StepStatus.FAILED }
                val pending = state.stepRows.count { it.status == StepRowState.StepStatus.WAITING }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    SummaryChip("$passed passed", Color(0xFF639922))
                    SummaryChip("$failed failed", Color(0xFFE24B4A))
                    SummaryChip("$pending pending", Color.Gray)
                }
                Spacer(Modifier.height(8.dp))
            }

            itemsIndexed(state.stepRows) { index, row ->
                FlowStepRow(
                    index = index,
                    flows = flows,
                    row = row,
                    onClick = { viewModel.toggleExpand(index) }
                )
            }
        }
    }
}

@Composable
fun FlowStatusViewModelFactory(
    flows: List<Flow>,
    config: ResolvedConfig,
    application: android.app.Application
) = object : androidx.lifecycle.ViewModelProvider.Factory {
    override fun <T : androidx.lifecycle.ViewModel> create(modelClass: Class<T>): T {
        @Suppress("UNCHECKED_CAST")
        return FlowStatusViewModel(application, flows, config) as T
    }
}

@Composable
fun FlowStepRow(
    index: Int,
    flows: List<Flow>,
    row: StepRowState,
    onClick: () -> Unit
) {
    val stepDef = flows.flatMap { it.steps ?: emptyList() }.getOrNull(index)
    val borderColor = when (row.status) {
        StepRowState.StepStatus.PASSED  -> Color(0xFF639922)
        StepRowState.StepStatus.FAILED  -> Color(0xFFE24B4A)
        StepRowState.StepStatus.RUNNING -> MaterialTheme.colorScheme.primary
        StepRowState.StepStatus.WAITING -> MaterialTheme.colorScheme.outlineVariant
    }
    val alpha = if (row.status == StepRowState.StepStatus.WAITING) 0.5f else 1f

    Card(
        modifier = Modifier.fillMaxWidth().alpha(alpha),
        shape = RoundedCornerShape(8.dp),
        border = BorderStroke(0.5.dp, borderColor)
    ) {
        Column {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .clickable(enabled = row.status != StepRowState.StepStatus.WAITING) { onClick() }
                    .padding(horizontal = 12.dp, vertical = 8.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                when (row.status) {
                    StepRowState.StepStatus.PASSED ->
                        Icon(Icons.Default.CheckCircle, null, tint = Color(0xFF639922),
                             modifier = Modifier.size(16.dp))
                    StepRowState.StepStatus.FAILED ->
                        Icon(Icons.Default.Cancel, null, tint = Color(0xFFE24B4A),
                             modifier = Modifier.size(16.dp))
                    StepRowState.StepStatus.RUNNING ->
                        CircularProgressIndicator(modifier = Modifier.size(16.dp), strokeWidth = 2.dp)
                    StepRowState.StepStatus.WAITING ->
                        Box(modifier = Modifier.size(16.dp)
                            .background(Color.Gray.copy(alpha = 0.3f), CircleShape))
                }
                Column(modifier = Modifier.weight(1f)) {
                    Text(stepDef?.step?.substringAfterLast('.') ?: "step_$index",
                         style = MaterialTheme.typography.bodySmall, fontWeight = FontWeight.Medium)
                    Text(stepDef?.step ?: "", style = MaterialTheme.typography.labelSmall,
                         fontFamily = FontFamily.Monospace,
                         color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
                row.result?.let { r ->
                    Text("${r.durationMs.toLong()}ms", style = MaterialTheme.typography.labelSmall,
                         fontFamily = FontFamily.Monospace,
                         color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
            }
            AnimatedVisibility(visible = row.expanded) {
                StepDetailPanel(row.result)
            }
        }
    }
}

@Composable
fun StepDetailPanel(result: StepResult?) {
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.4f))
            .padding(12.dp),
        verticalArrangement = Arrangement.spacedBy(4.dp)
    ) {
        if (result == null) {
            Text("Running…", style = MaterialTheme.typography.bodySmall,
                 color = MaterialTheme.colorScheme.primary)
        } else {
            if (result.metadata.isNotEmpty()) {
                val items = result.metadata.entries.toList()
                items.chunked(2).forEach { pair ->
                    Row(modifier = Modifier.fillMaxWidth()) {
                        pair.forEach { (k, v) ->
                            Column(modifier = Modifier.weight(1f)) {
                                Text(k.uppercase(), style = MaterialTheme.typography.labelSmall,
                                     color = MaterialTheme.colorScheme.onSurfaceVariant)
                                Text(v.toString(), style = MaterialTheme.typography.bodySmall,
                                     fontFamily = FontFamily.Monospace, fontWeight = FontWeight.Medium)
                            }
                        }
                    }
                }
            }
            result.error?.let { err ->
                Spacer(Modifier.height(6.dp))
                Text(err, style = MaterialTheme.typography.bodySmall,
                     color = MaterialTheme.colorScheme.error)
            }
        }
    }
}

@Composable
fun SummaryChip(label: String, color: Color) {
    Box(
        modifier = Modifier
            .background(color.copy(alpha = 0.12f), RoundedCornerShape(6.dp))
            .padding(horizontal = 8.dp, vertical = 4.dp)
    ) {
        Text(label, style = MaterialTheme.typography.labelSmall, color = color,
             fontWeight = FontWeight.Medium)
    }
}
