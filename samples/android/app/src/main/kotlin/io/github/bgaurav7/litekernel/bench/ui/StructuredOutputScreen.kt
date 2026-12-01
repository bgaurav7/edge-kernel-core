package io.github.bgaurav7.litekernel.bench.ui

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.foundation.layout.size
import androidx.compose.ui.res.painterResource
import io.github.bgaurav7.litekernel.bench.R
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.ScrollableTabRow
import androidx.compose.material3.Surface
import androidx.compose.material3.Tab
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.livedata.observeAsState
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import androidx.lifecycle.viewmodel.compose.viewModel
import io.github.bgaurav7.litekernel.bench.harness.ModelPathResolver
import io.github.bgaurav7.litekernel.bench.ui.structured.SCHEMA_PRESETS
import io.github.bgaurav7.litekernel.bench.ui.structured.StructuredOutputViewModel

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun StructuredOutputScreen(modifier: Modifier = Modifier) {
    val vm: StructuredOutputViewModel = viewModel()
    val output by vm.output.observeAsState("")
    val testOutput by vm.testOutput.observeAsState("")
    val status by vm.status.observeAsState("")
    val busy by vm.isBusy.observeAsState(false)
    val testRunning by vm.isTestRunning.observeAsState(false)
    val selectedModel by vm.selectedModelRel.collectAsState()

    var selectedIndex by remember { mutableIntStateOf(0) }
    var prompt by remember { mutableStateOf(SCHEMA_PRESETS[0].examplePrompt) }
    val context = LocalContext.current
    val models = remember(context) { ModelPathResolver.listModels(context) }

    LaunchedEffect(Unit) { vm.refreshModelStatus() }

    val preset = SCHEMA_PRESETS[selectedIndex]

    Scaffold(
        modifier = modifier,
        topBar = {
            TopAppBar(
                title = { Text("Structured Output") },
                navigationIcon = {
                    Icon(
                        painter = painterResource(R.drawable.ic_logo_litekernel),
                        contentDescription = null,
                        modifier = Modifier.size(32.dp).padding(start = 12.dp),
                        tint = MaterialTheme.colorScheme.primary
                    )
                }
            )
        }
    ) { padding ->
        Column(
            modifier = Modifier
                .padding(padding)
                .padding(horizontal = 16.dp, vertical = 12.dp)
                .fillMaxSize()
                .verticalScroll(rememberScrollState())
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
                    TextButton(onClick = { modelMenuExpanded = true }, enabled = !busy && !testRunning) {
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

            Text("JSON Schema Preset", style = MaterialTheme.typography.labelSmall,
                color = MaterialTheme.colorScheme.outline)
            Spacer(Modifier.height(4.dp))
            ScrollableTabRow(selectedTabIndex = selectedIndex, edgePadding = 0.dp) {
                SCHEMA_PRESETS.forEachIndexed { i, p ->
                    Tab(
                        selected = selectedIndex == i,
                        onClick = {
                            selectedIndex = i
                            prompt = SCHEMA_PRESETS[i].examplePrompt
                        },
                        text = { Text(p.name) }
                    )
                }
            }

            Spacer(Modifier.height(12.dp))
            Text("Schema", style = MaterialTheme.typography.labelSmall,
                color = MaterialTheme.colorScheme.outline)
            Spacer(Modifier.height(4.dp))
            Surface(
                shape = RoundedCornerShape(6.dp),
                color = MaterialTheme.colorScheme.surfaceVariant
            ) {
                Text(
                    text = preset.schema,
                    modifier = Modifier.padding(8.dp).fillMaxWidth(),
                    style = MaterialTheme.typography.bodySmall.copy(fontFamily = FontFamily.Monospace)
                )
            }

            Spacer(Modifier.height(12.dp))
            Text("Prompt", style = MaterialTheme.typography.labelSmall,
                color = MaterialTheme.colorScheme.outline)
            Spacer(Modifier.height(4.dp))
            OutlinedTextField(
                value = prompt,
                onValueChange = { prompt = it },
                modifier = Modifier.fillMaxWidth().height(80.dp),
                enabled = !busy,
                maxLines = 4
            )

            Spacer(Modifier.height(12.dp))
            Row {
                Button(
                    onClick = { vm.run(prompt.trim(), preset) },
                    enabled = !busy && !testRunning && prompt.isNotBlank()
                ) {
                    Text(if (busy) "Running…" else "Run")
                }
                Spacer(Modifier.width(8.dp))
                OutlinedButton(
                    onClick = { vm.runTests() },
                    enabled = !busy && !testRunning
                ) {
                    Text(if (testRunning) "Testing…" else "Run All Tests")
                }
            }

            if (output.isNotEmpty() || testOutput.isNotEmpty()) {
                Spacer(Modifier.height(12.dp))
                Text("Output", style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.outline)
                Spacer(Modifier.height(4.dp))
                Surface(
                    shape = RoundedCornerShape(6.dp),
                    color = MaterialTheme.colorScheme.surfaceVariant
                ) {
                    Text(
                        text = if (testOutput.isNotEmpty()) testOutput else output,
                        modifier = Modifier.padding(8.dp).fillMaxWidth(),
                        style = MaterialTheme.typography.bodySmall.copy(fontFamily = FontFamily.Monospace)
                    )
                }
            }

            Spacer(Modifier.height(8.dp))
            Text(status, style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.outline)
        }
    }
}
