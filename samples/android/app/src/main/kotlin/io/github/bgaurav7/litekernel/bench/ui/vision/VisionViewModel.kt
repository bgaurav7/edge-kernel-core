package io.github.bgaurav7.litekernel.bench.ui.vision

import android.app.Application
import android.net.Uri
import android.util.Log
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import io.github.bgaurav7.litekernel.core.ai.AiAccelerator
import io.github.bgaurav7.litekernel.core.ai.litertlm.LiteRtLmChatCompletion
import io.github.bgaurav7.litekernel.core.ai.AiHistoryOverflowPolicy
import io.github.bgaurav7.litekernel.core.ai.AiSettings
import io.github.bgaurav7.litekernel.core.ai.ChatMessage
import io.github.bgaurav7.litekernel.core.ai.ChatRole
import io.github.bgaurav7.litekernel.bench.media.MediaContentParts
import io.github.bgaurav7.litekernel.core.ai.ContentPart
import io.github.bgaurav7.litekernel.core.ai.ContentPartType
import io.github.bgaurav7.litekernel.core.ai.ExecutionSettings
import io.github.bgaurav7.litekernel.core.ai.MetadataKeys
import io.github.bgaurav7.litekernel.core.ai.MetadataValues
import io.github.bgaurav7.litekernel.core.ai.FinishReason
import io.github.bgaurav7.litekernel.bench.harness.ModelPathResolver
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import java.io.File

private const val TAG = "VisionViewModel"

sealed interface VisionUiState {
    data object Idle : VisionUiState
    data object Loading : VisionUiState
    data class Result(val response: String) : VisionUiState
    data class Error(val message: String) : VisionUiState
}

class VisionViewModel(application: Application) : AndroidViewModel(application) {

    private val _state = MutableStateFlow<VisionUiState>(VisionUiState.Idle)
    val state: StateFlow<VisionUiState> = _state

    private val connectorMutex = Mutex()
    private var cachedConnector: LiteRtLmChatCompletion? = null

    private val _selectedModelRel = MutableStateFlow(
        ModelPathResolver.listModels(application).first()
    )
    val selectedModelRel: StateFlow<String> = _selectedModelRel

    fun modelAbsolutePath(): String =
        File(getApplication<Application>().filesDir, _selectedModelRel.value).absolutePath

    fun setModel(rel: String) {
        if (_selectedModelRel.value == rel) return
        viewModelScope.launch {
            connectorMutex.withLock { cachedConnector = null }
            _selectedModelRel.value = rel
        }
    }

    fun analyseImageFromUri(uri: Uri, prompt: String) {
        viewModelScope.launch(Dispatchers.IO) {
            _state.value = VisionUiState.Loading

            val bytes = try {
                getApplication<Application>().contentResolver.openInputStream(uri)
                    ?.use { it.readBytes() }
            } catch (e: Exception) {
                Log.e(TAG, "Failed to open image URI", e)
                null
            } catch (e: OutOfMemoryError) {
                Log.e(TAG, "Image too large to load into memory", e)
                _state.value = VisionUiState.Error("Image is too large — try a smaller image")
                return@launch
            }

            if (bytes == null) {
                _state.value = VisionUiState.Error("Failed to read image")
                return@launch
            }

            val history = listOf(
                ChatMessage(
                    ChatRole.USER,
                    listOf(
                        MediaContentParts.fromText(prompt),
                        MediaContentParts.fromImageBytes(bytes),
                    ),
                    emptyList(),
                    emptyMap(),
                )
            )
            runInference(history)
        }
    }

    fun analyseImageFromPath(imagePath: String, prompt: String) {
        viewModelScope.launch(Dispatchers.IO) {
            _state.value = VisionUiState.Loading

            val history = listOf(
                ChatMessage(
                    ChatRole.USER,
                    listOf(
                        MediaContentParts.fromText(prompt),
                        MediaContentParts.fromImageFile(imagePath),
                    ),
                    emptyList(),
                    emptyMap(),
                )
            )
            runInference(history)
        }
    }

    private suspend fun runInference(history: List<ChatMessage>) {
        val modelPath = modelAbsolutePath()
        if (!File(modelPath).isFile) {
            _state.value = VisionUiState.Error("Model not found at $modelPath")
            return
        }

        val connector = connectorForPath(modelPath)

        val info = withContext(Dispatchers.IO) { connector.fetchModelInfo() }
        if (info.attributes[MetadataKeys.VISION_AVAILABLE] != MetadataValues.VALUE_TRUE) {
            _state.value = VisionUiState.Error(
                "Vision not available on this device — GPU backend failed or model lacks vision weights."
            )
            return
        }

        val exec = ExecutionSettings(0.2f, 512, 0.95f, emptyList(), 1, emptyList())
        val result = withContext(Dispatchers.IO) {
            connector.runCompletion(history, exec)
        }

        _state.value = when (result.finishReason) {
            FinishReason.STOP -> VisionUiState.Result(result.text.ifEmpty { "(empty response)" })
            else -> VisionUiState.Error(result.metadata[MetadataKeys.ERROR] ?: "Inference failed")
        }
    }

    private suspend fun connectorForPath(modelPath: String): LiteRtLmChatCompletion =
        connectorMutex.withLock {
            cachedConnector ?: run {
                val settings = AiSettings(modelPath)
                settings.accelerator = AiAccelerator.AUTO
                settings.enableVision = true
                settings.visionAccelerator = AiAccelerator.GPU
                settings.allowFallback = true
                settings.waitTimeoutSeconds = 120
                settings.historyOverflowPolicy = AiHistoryOverflowPolicy.STOP
                LiteRtLmChatCompletion(modelPath, settings).also { cachedConnector = it }
            }
        }
}
