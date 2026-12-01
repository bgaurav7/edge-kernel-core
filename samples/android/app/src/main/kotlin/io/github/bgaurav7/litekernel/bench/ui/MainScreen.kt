package io.github.bgaurav7.litekernel.bench.ui

import android.os.Build
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.foundation.layout.size
import androidx.compose.ui.res.painterResource
import io.github.bgaurav7.litekernel.bench.R
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.ArrowDropDown
import androidx.compose.material.icons.filled.CheckCircle
import androidx.compose.material.icons.filled.Cancel
import androidx.compose.material.icons.filled.ExpandLess
import androidx.compose.material.icons.filled.ChevronRight
import androidx.compose.material3.*
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.viewmodel.compose.viewModel
import io.github.bgaurav7.litekernel.bench.harness.PreflightResult
import io.github.bgaurav7.litekernel.bench.harness.ResolvedConfig
import io.github.bgaurav7.litekernel.bench.harness.TestOption
import io.github.bgaurav7.litekernel.bench.harness.TestTag

@Composable
fun MainScreen(
    viewModel: MainViewModel = viewModel(),
    onNavigateToTest: (testId: String, config: ResolvedConfig) -> Unit,
    onNavigateToStatus: (flowFiles: List<String>, config: ResolvedConfig) -> Unit
) {
    val state by viewModel.state.collectAsStateWithLifecycle()

    Scaffold(
        topBar = {
            @OptIn(ExperimentalMaterial3Api::class)
            TopAppBar(
                title = { Text("LiteKernel Bench") },
                navigationIcon = {
                    Icon(
                        painter = painterResource(R.drawable.ic_logo_litekernel),
                        contentDescription = null,
                        modifier = Modifier.size(32.dp).padding(start = 12.dp),
                        tint = MaterialTheme.colorScheme.primary
                    )
                }
            )
        },
        bottomBar = {
            if (state.mode == AppMode.RUN) {
                Column {
                    HorizontalDivider()
                    Button(
                        onClick = {
                            val flowFiles = state.rows.filter { it.checked }.flatMap { it.test.flowFiles() }
                            val config = state.rows.firstOrNull { it.checked }
                                ?.let { viewModel.resolvedConfig(it.test.id) }
                                ?: ResolvedConfig("default")
                            onNavigateToStatus(flowFiles, config)
                        },
                        enabled = state.allReady && state.checkedCount > 0,
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(horizontal = 16.dp, vertical = 12.dp)
                    ) {
                        Text("Run ${state.checkedCount} flow${if (state.checkedCount != 1) "s" else ""}")
                    }
                }
            }
        }
    ) { padding ->
        LazyColumn(
            modifier = Modifier.padding(padding),
            contentPadding = PaddingValues(horizontal = 16.dp, vertical = 12.dp),
            verticalArrangement = Arrangement.spacedBy(6.dp)
        ) {

            item {
                ModeToggle(mode = state.mode, onSelect = { viewModel.setMode(it) })
                Spacer(Modifier.height(12.dp))
            }

            if (state.mode == AppMode.RUN) {
                item {
                    BenchOptionsRow(
                        iterations = state.benchIterations,
                        warmup = state.benchWarmup,
                        onChange = { iter, warm -> viewModel.setBenchOptions(iter, warm) }
                    )
                    Spacer(Modifier.height(8.dp))
                }
            }

            item {
                Text(
                    "TESTS",
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    modifier = Modifier.padding(bottom = 4.dp)
                )
            }

            if (state.rows.isEmpty()) {
                item {
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(32.dp),
                        contentAlignment = Alignment.Center
                    ) {
                        Text(
                            "No tests registered yet",
                            style = MaterialTheme.typography.bodyMedium,
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                    }
                }
            }

            items(state.rows, key = { it.test.id }) { row ->
                TestRow(
                    row = row,
                    mode = state.mode,
                    onExpand = { viewModel.toggleExpand(row.test.id) },
                    onCheck = { viewModel.toggleChecked(row.test.id) },
                    onOption = { key, v -> viewModel.setOption(row.test.id, key, v) },
                    onRun = {
                        val config = viewModel.resolvedConfig(row.test.id)
                        if (state.mode == AppMode.MANUAL) {
                            onNavigateToTest(row.test.id, config)
                        } else {
                            onNavigateToStatus(row.test.flowFiles(), config)
                        }
                    }
                )
            }

        }
    }
}

@Composable
fun ModeToggle(mode: AppMode, onSelect: (AppMode) -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .border(0.5.dp, MaterialTheme.colorScheme.outlineVariant, RoundedCornerShape(8.dp))
            .clip(RoundedCornerShape(8.dp))
    ) {
        AppMode.entries.forEach { m ->
            Box(
                modifier = Modifier
                    .weight(1f)
                    .background(
                        if (m == mode) MaterialTheme.colorScheme.primaryContainer
                        else Color.Transparent
                    )
                    .clickable { onSelect(m) }
                    .padding(vertical = 8.dp),
                contentAlignment = Alignment.Center
            ) {
                Text(
                    text = m.name.lowercase().replaceFirstChar { it.uppercase() },
                    style = MaterialTheme.typography.labelMedium,
                    fontWeight = if (m == mode) FontWeight.Medium else FontWeight.Normal,
                    color = if (m == mode) MaterialTheme.colorScheme.onPrimaryContainer
                            else MaterialTheme.colorScheme.onSurfaceVariant
                )
            }
        }
    }
}

@Composable
fun BenchOptionsRow(iterations: Int, warmup: Int, onChange: (Int, Int) -> Unit) {
    val iterChoices = listOf(1, 5, 10, 20, 50)
    val warmupChoices = listOf(0, 1, 2, 5)
    Row(
        modifier = Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.spacedBy(12.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Text("Iterations", style = MaterialTheme.typography.bodySmall,
             modifier = Modifier.weight(1f))
        DropdownChip(
            selected = iterations.toString(),
            choices = iterChoices.map { it.toString() },
            onSelect = { onChange(it.toInt(), warmup) }
        )
        Text("Warmup", style = MaterialTheme.typography.bodySmall,
             modifier = Modifier.weight(1f))
        DropdownChip(
            selected = warmup.toString(),
            choices = warmupChoices.map { it.toString() },
            onSelect = { onChange(iterations, it.toInt()) }
        )
    }
}

@Composable
fun DropdownChip(selected: String, choices: List<String>, onSelect: (String) -> Unit) {
    var expanded by remember { mutableStateOf(false) }
    Box {
        OutlinedButton(onClick = { expanded = true }, contentPadding = PaddingValues(horizontal = 10.dp, vertical = 4.dp)) {
            Text(selected, style = MaterialTheme.typography.bodySmall)
            Icon(Icons.Default.ArrowDropDown, null, modifier = Modifier.size(16.dp))
        }
        DropdownMenu(expanded = expanded, onDismissRequest = { expanded = false }) {
            choices.forEach { c ->
                DropdownMenuItem(text = { Text(c) }, onClick = { onSelect(c); expanded = false })
            }
        }
    }
}

@Composable
fun TestRow(
    row: TestRowState,
    mode: AppMode,
    onExpand: () -> Unit,
    onCheck: () -> Unit,
    onOption: (String, String) -> Unit,
    onRun: () -> Unit
) {
    val borderColor = when {
        row.expanded && row.preflight is PreflightResult.Error -> MaterialTheme.colorScheme.error
        row.expanded -> MaterialTheme.colorScheme.primary
        else -> MaterialTheme.colorScheme.outlineVariant
    }
    Card(
        modifier = Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(10.dp),
        border = androidx.compose.foundation.BorderStroke(0.5.dp, borderColor)
    ) {
        Column {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .clickable { onExpand() }
                    .padding(horizontal = 12.dp, vertical = 10.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                if (mode == AppMode.RUN) {
                    Checkbox(checked = row.checked, onCheckedChange = { onCheck() },
                             modifier = Modifier.size(20.dp))
                    Spacer(Modifier.width(8.dp))
                }
                Column(modifier = Modifier.weight(1f)) {
                    Text(row.test.name, style = MaterialTheme.typography.bodyMedium,
                         fontWeight = FontWeight.Medium)
                    Text(row.test.description, style = MaterialTheme.typography.bodySmall,
                         color = MaterialTheme.colorScheme.onSurfaceVariant)
                    Row(
                        horizontalArrangement = Arrangement.spacedBy(4.dp),
                        modifier = Modifier.padding(top = 4.dp)
                    ) {
                        row.test.tags.forEach { tag -> TestTagChip(tag) }
                    }
                }
                Icon(
                    imageVector = if (row.expanded) Icons.Default.ExpandLess else Icons.Default.ChevronRight,
                    contentDescription = null,
                    tint = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }

            AnimatedVisibility(visible = row.expanded) {
                Column(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.4f))
                        .padding(horizontal = 12.dp, vertical = 10.dp)
                ) {
                    if (mode == AppMode.RUN) {
                        Text("FLOWS", style = MaterialTheme.typography.labelSmall,
                             color = MaterialTheme.colorScheme.onSurfaceVariant,
                             modifier = Modifier.padding(bottom = 4.dp))
                        row.test.flowFiles().forEach { file ->
                            Text(file, style = MaterialTheme.typography.bodySmall,
                                 color = MaterialTheme.colorScheme.onSurfaceVariant,
                                 modifier = Modifier.padding(vertical = 1.dp))
                        }
                    } else {
                        if (row.test.options.isNotEmpty()) {
                            Text("OPTIONS", style = MaterialTheme.typography.labelSmall,
                                 color = MaterialTheme.colorScheme.onSurfaceVariant,
                                 modifier = Modifier.padding(bottom = 4.dp))
                            row.test.options.forEach { opt ->
                                OptionRow(
                                    option = opt,
                                    selected = row.selectedOptions[opt.key] ?: opt.default,
                                    onSelect = { v -> onOption(opt.key, v) }
                                )
                            }
                        }
                    }
                    Spacer(Modifier.height(8.dp))
                    PreflightStatusRow(row.preflight)
                    Spacer(Modifier.height(8.dp))
                    if (mode == AppMode.MANUAL) {
                        Button(
                            onClick = onRun,
                            enabled = row.preflight is PreflightResult.Ready,
                            modifier = Modifier.fillMaxWidth()
                        ) { Text("Run") }
                    }
                }
            }
        }
    }
}

@Composable
fun PreflightStatusRow(status: PreflightResult) {
    val (dotColor, message) = when (status) {
        PreflightResult.Idle              -> Pair(Color.Gray, "Ready to run")
        is PreflightResult.Checking       -> Pair(Color(0xFFEF9F27), status.message)
        PreflightResult.Ready             -> Pair(Color(0xFF639922), "All checks passed")
        is PreflightResult.Error          -> Pair(Color(0xFFE24B4A), status.message)
    }
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .background(dotColor.copy(alpha = 0.08f), RoundedCornerShape(6.dp))
            .padding(horizontal = 8.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(6.dp)
    ) {
        Box(modifier = Modifier.size(7.dp).background(dotColor, CircleShape))
        Text(message, style = MaterialTheme.typography.bodySmall, color = dotColor)
    }
}

@Composable
fun OptionRow(option: TestOption, selected: String, onSelect: (String) -> Unit) {
    var expanded by remember { mutableStateOf(false) }
    Row(
        modifier = Modifier.fillMaxWidth().padding(vertical = 4.dp),
        horizontalArrangement = Arrangement.SpaceBetween,
        verticalAlignment = Alignment.CenterVertically
    ) {
        Text(option.label, style = MaterialTheme.typography.bodySmall, fontWeight = FontWeight.Medium)
        Box {
            Row(modifier = Modifier.clickable { expanded = true },
                verticalAlignment = Alignment.CenterVertically) {
                Text(selected, style = MaterialTheme.typography.bodySmall,
                     color = MaterialTheme.colorScheme.onSurfaceVariant)
                Icon(Icons.Default.ArrowDropDown, null, modifier = Modifier.size(16.dp))
            }
            DropdownMenu(expanded = expanded, onDismissRequest = { expanded = false }) {
                option.choices.forEach { c ->
                    DropdownMenuItem(text = { Text(c) }, onClick = { onSelect(c); expanded = false })
                }
            }
        }
    }
}

@Composable
fun TestTagChip(tag: TestTag) {
    val (bg, fg, label) = when (tag) {
        TestTag.MANUAL -> Triple(Color(0xFFE1F5EE), Color(0xFF085041), "manual")
        TestTag.AUTO   -> Triple(Color(0xFFE1ECFF), Color(0xFF0A3977), "auto")
        TestTag.BENCH  -> Triple(Color(0xFFFFAEDA), Color(0xFF633806), "bench")
    }
    Box(
        modifier = Modifier
            .background(bg, RoundedCornerShape(4.dp))
            .padding(horizontal = 5.dp, vertical = 2.dp)
    ) {
        Text(label, style = MaterialTheme.typography.labelSmall,
             fontSize = 10.sp, color = fg, fontWeight = FontWeight.Medium)
    }
}
