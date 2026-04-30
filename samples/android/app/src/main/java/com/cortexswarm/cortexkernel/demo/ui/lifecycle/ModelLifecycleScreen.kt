package com.cortexswarm.cortexkernel.demo.ui.lifecycle

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.lifecycle.ViewModel
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.viewModelScope
import androidx.lifecycle.viewmodel.compose.viewModel
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatMessage
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatRole
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPart
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPartType
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ExecutionSettings
import com.cortexswarm.cortexkernel.demo.harness.AppContextHolder
import com.cortexswarm.cortexkernel.demo.harness.EngineHolder
import com.cortexswarm.cortexkernel.demo.harness.ModelPathResolver
import com.cortexswarm.cortexkernel.demo.harness.ResolvedConfig
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

data class ModelLifecycleState(
    val loaded:       Boolean = false,
    val busy:         Boolean = false,
    val status:       String  = "",
    val loadTimeMs:   Long?   = null,
    val warmUpTimeMs: Long?   = null,
    val engineKey:    String? = null
)

class ModelLifecycleViewModel : ViewModel() {

    private val _state = MutableStateFlow(ModelLifecycleState())
    val state: StateFlow<ModelLifecycleState> = _state.asStateFlow()

    fun load(config: ResolvedConfig) {
        _state.update { it.copy(busy = true, status = "Loading model…") }
        val relativePath = config.model.takeIf { it != "default" }
            ?: "litertlm/gemma-4-E2B-it.litertlm"
        val backend = config.backend

        viewModelScope.launch(Dispatchers.IO) {
            val app = AppContextHolder.app
            val path = ModelPathResolver.resolve(app, relativePath)
            val key  = EngineHolder.keyFor(path, backend)
            val t0   = System.currentTimeMillis()
            runCatching { EngineHolder.load(path, backend) }
                .onSuccess {
                    val ms = System.currentTimeMillis() - t0
                    _state.update {
                        it.copy(
                            loaded     = true,
                            busy       = false,
                            status     = "Loaded in ${ms} ms",
                            loadTimeMs = ms,
                            engineKey  = key
                        )
                    }
                }
                .onFailure { e ->
                    _state.update {
                        it.copy(busy = false, status = "Load failed: ${e.message}")
                    }
                }
        }
    }

    fun warmUp() {
        val key    = _state.value.engineKey ?: return
        val engine = EngineHolder.get(key)   ?: return
        _state.update { it.copy(busy = true, status = "Running warm-up…") }

        viewModelScope.launch(Dispatchers.IO) {
            val part    = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = "Hi" }
            val message = ChatMessage(ChatRole.USER, listOf(part), emptyList(), emptyMap())
            val exec    = ExecutionSettings(0.1f, 4, 1.0f, emptyList(), 1, emptyList())
            val t0      = System.currentTimeMillis()
            runCatching { engine.runCompletion(listOf(message), exec) }
                .onSuccess {
                    val ms = System.currentTimeMillis() - t0
                    _state.update {
                        it.copy(
                            busy         = false,
                            status       = "Warm-up done in ${ms} ms",
                            warmUpTimeMs = ms
                        )
                    }
                }
                .onFailure { e ->
                    _state.update {
                        it.copy(busy = false, status = "Warm-up failed: ${e.message}")
                    }
                }
        }
    }

    fun unload() {
        val key = _state.value.engineKey ?: return
        _state.update { it.copy(busy = true, status = "Unloading…") }
        viewModelScope.launch(Dispatchers.IO) {
            EngineHolder.unload(key)
            _state.update {
                it.copy(
                    loaded       = false,
                    busy         = false,
                    status       = "Unloaded",
                    engineKey    = null,
                    loadTimeMs   = null,
                    warmUpTimeMs = null
                )
            }
        }
    }
}

@Composable
fun ModelLifecycleScreen(
    config:    ResolvedConfig,
    viewModel: ModelLifecycleViewModel = viewModel()
) {
    val state by viewModel.state.collectAsStateWithLifecycle()

    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        Text("Model Lifecycle", style = MaterialTheme.typography.titleMedium)

        InfoCard(label = "Model",   value = config.model)
        InfoCard(label = "Backend", value = config.backend)
        StateIndicator(loaded = state.loaded)
        state.loadTimeMs?.let   { InfoCard(label = "Load time",   value = "${it} ms") }
        state.warmUpTimeMs?.let { InfoCard(label = "Warm-up",     value = "${it} ms") }

        Divider()

        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Button(
                onClick  = { viewModel.load(config) },
                enabled  = !state.busy && !state.loaded,
                modifier = Modifier.weight(1f)
            ) { Text("Load") }
            OutlinedButton(
                onClick  = { viewModel.warmUp() },
                enabled  = !state.busy && state.loaded,
                modifier = Modifier.weight(1f)
            ) { Text("Warm Up") }
            OutlinedButton(
                onClick  = { viewModel.unload() },
                enabled  = !state.busy && state.loaded,
                modifier = Modifier.weight(1f),
                colors   = ButtonDefaults.outlinedButtonColors(
                    contentColor = MaterialTheme.colorScheme.error
                )
            ) { Text("Unload") }
        }

        if (state.busy) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                CircularProgressIndicator(modifier = Modifier.size(16.dp), strokeWidth = 2.dp)
                Text(state.status, style = MaterialTheme.typography.bodySmall)
            }
        } else if (state.status.isNotEmpty()) {
            Text(state.status,
                 style = MaterialTheme.typography.bodySmall,
                 color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
    }
}

@Composable
private fun InfoCard(label: String, value: String) {
    Column(modifier = Modifier.fillMaxWidth()) {
        Text(label.uppercase(),
             style = MaterialTheme.typography.labelSmall,
             color = MaterialTheme.colorScheme.onSurfaceVariant)
        Text(value,
             style      = MaterialTheme.typography.bodySmall,
             fontFamily = FontFamily.Monospace)
    }
}

@Composable
private fun StateIndicator(loaded: Boolean) {
    val (bg, fg, label) = if (loaded) {
        Triple(Color(0xFFE1F5EE), Color(0xFF085041), "LOADED")
    } else {
        Triple(MaterialTheme.colorScheme.surfaceVariant,
               MaterialTheme.colorScheme.onSurfaceVariant,
               "UNLOADED")
    }
    Box(
        modifier = Modifier
            .background(bg, RoundedCornerShape(6.dp))
            .padding(horizontal = 10.dp, vertical = 4.dp)
    ) {
        Text(label,
             style      = MaterialTheme.typography.labelMedium,
             color      = fg,
             fontWeight = FontWeight.Medium)
    }
}
