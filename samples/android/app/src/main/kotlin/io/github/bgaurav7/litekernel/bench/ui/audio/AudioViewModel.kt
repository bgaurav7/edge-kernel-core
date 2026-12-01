package io.github.bgaurav7.litekernel.bench.ui.audio

import android.app.Application
import android.media.AudioFormat
import android.media.AudioRecord
import android.media.MediaRecorder
import android.net.Uri
import android.util.Log
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import io.github.bgaurav7.litekernel.bench.media.MediaContentParts
import io.github.bgaurav7.litekernel.core.ai.AiAccelerator
import io.github.bgaurav7.litekernel.core.ai.litertlm.LiteRtLmChatCompletion
import io.github.bgaurav7.litekernel.core.ai.AiHistoryOverflowPolicy
import io.github.bgaurav7.litekernel.core.ai.AiSettings
import io.github.bgaurav7.litekernel.core.ai.ChatMessage
import io.github.bgaurav7.litekernel.core.ai.ChatRole
import io.github.bgaurav7.litekernel.core.ai.ContentPart
import io.github.bgaurav7.litekernel.core.ai.ContentPartType
import io.github.bgaurav7.litekernel.core.ai.ExecutionSettings
import io.github.bgaurav7.litekernel.core.ai.MetadataKeys
import io.github.bgaurav7.litekernel.core.ai.MetadataValues
import io.github.bgaurav7.litekernel.core.ai.FinishReason
import io.github.bgaurav7.litekernel.bench.harness.ModelPathResolver
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.UUID

private const val TAG = "AudioViewModel"
private const val SAMPLE_RATE = 16000

data class AudioLine(
    val id: UUID = UUID.randomUUID(),
    val tag: String,   // "user" | "assistant" | "error"
    val text: String,
)

sealed interface AudioUiState {
    data object Idle : AudioUiState
    data object Loading : AudioUiState
    // Model loaded but audioAvailable=false — model lacks audio weights.
    data object ModelNotSupported : AudioUiState
    data class Error(val message: String) : AudioUiState
}

class AudioViewModel(application: Application) : AndroidViewModel(application) {

    private val _state = MutableStateFlow<AudioUiState>(AudioUiState.Idle)
    val state: StateFlow<AudioUiState> = _state

    private val _lines = MutableStateFlow<List<AudioLine>>(emptyList())
    val lines: StateFlow<List<AudioLine>> = _lines

    private val _isRecording = MutableStateFlow(false)
    val isRecording: StateFlow<Boolean> = _isRecording

    private val connectorMutex = Mutex()
    private var cachedConnector: LiteRtLmChatCompletion? = null

    private var recordingJob: Job? = null
    // Written only by the recording coroutine; read after recordingJob.join().
    private var pcmBytes = ByteArray(0)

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

    fun reset() {
        _state.value = AudioUiState.Idle
        _lines.value = emptyList()
    }

    // Called by AudioScreen after RECORD_AUDIO permission is confirmed granted.
    fun startRecording() {
        if (_isRecording.value) return
        val minBuffer = AudioRecord.getMinBufferSize(
            SAMPLE_RATE, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT
        ).coerceAtLeast(4096)

        val record = AudioRecord(
            MediaRecorder.AudioSource.MIC, SAMPLE_RATE,
            AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT, minBuffer * 4
        )
        if (record.state != AudioRecord.STATE_INITIALIZED) {
            Log.e(TAG, "AudioRecord init failed")
            _state.value = AudioUiState.Error("Microphone initialisation failed")
            record.release()
            return
        }

        pcmBytes = ByteArray(0)
        _isRecording.value = true
        record.startRecording()

        recordingJob = viewModelScope.launch(Dispatchers.IO) {
            val collected = mutableListOf<Byte>()
            val chunk = ByteArray(minBuffer)
            try {
                while (isActive && _isRecording.value) {
                    val n = record.read(chunk, 0, chunk.size)
                    if (n > 0) repeat(n) { collected.add(chunk[it]) }
                }
            } finally {
                pcmBytes = collected.toByteArray()
                record.stop()
                record.release()
            }
        }
    }

    fun stopRecordingAndTranscribe() {
        if (!_isRecording.value) return
        _isRecording.value = false
        viewModelScope.launch(Dispatchers.IO) {
            recordingJob?.join()
            val wav = pcmToWav(pcmBytes, SAMPLE_RATE)
            _lines.update { it + AudioLine(tag = "user", text = "[Audio input]") }
            runInference(wav)
        }
    }

    fun transcribeAudioFromUri(uri: Uri) {
        viewModelScope.launch(Dispatchers.IO) {
            val bytes = try {
                getApplication<Application>().contentResolver.openInputStream(uri)
                    ?.use { it.readBytes() }
            } catch (e: Exception) {
                Log.e(TAG, "Failed to open audio URI", e)
                _state.value = AudioUiState.Error("Failed to read audio file")
                return@launch
            } catch (e: OutOfMemoryError) {
                Log.e(TAG, "Audio file too large", e)
                _state.value = AudioUiState.Error("Audio file is too large")
                return@launch
            }

            if (bytes == null) {
                _state.value = AudioUiState.Error("Failed to read audio file")
                return@launch
            }

            _lines.update { it + AudioLine(tag = "user", text = "[Audio file]") }
            runInference(bytes)
        }
    }

    private suspend fun runInference(audioBytes: ByteArray) {
        val modelPath = modelAbsolutePath()
        if (!File(modelPath).isFile) {
            _state.value = AudioUiState.Error("Model not found at $modelPath")
            return
        }
        _state.value = AudioUiState.Loading

        val connector = connectorForPath(modelPath)

        val info = withContext(Dispatchers.IO) { connector.fetchModelInfo() }
        if (info.attributes[MetadataKeys.AUDIO_AVAILABLE] != MetadataValues.VALUE_TRUE) {
            _state.value = AudioUiState.ModelNotSupported
            return
        }

        // data must be base64-encoded WAV (RIFF + PCM), 16 kHz mono — see MediaContentParts.
        val history = listOf(
            ChatMessage(
                ChatRole.USER,
                listOf(
                    MediaContentParts.fromText("Transcribe the following audio:"),
                    MediaContentParts.fromAudioBytes(audioBytes),
                ),
                emptyList(),
                emptyMap(),
            )
        )

        val exec = ExecutionSettings(0.2f, 512, 0.95f, emptyList(), 1, emptyList())
        val result = withContext(Dispatchers.IO) { connector.runCompletion(history, exec) }

        when (result.finishReason) {
            FinishReason.STOP -> {
                val text = result.text.ifEmpty { "(empty response)" }
                _lines.update { it + AudioLine(tag = "assistant", text = text) }
                _state.value = AudioUiState.Idle
            }
            else -> _state.value = AudioUiState.Error(
                result.metadata[MetadataKeys.ERROR] ?: "Transcription failed"
            )
        }
    }

    private suspend fun connectorForPath(modelPath: String): LiteRtLmChatCompletion =
        connectorMutex.withLock {
            cachedConnector ?: run {
                val settings = AiSettings(modelPath)
                settings.accelerator = AiAccelerator.AUTO
                settings.enableAudio = true
                // Audio executor always runs on CPU — no GPU audio path exists.
                settings.audioAccelerator = AiAccelerator.CPU
                settings.enableVision = false
                settings.allowFallback = true
                settings.waitTimeoutSeconds = 120
                settings.historyOverflowPolicy = AiHistoryOverflowPolicy.STOP
                LiteRtLmChatCompletion(modelPath, settings).also { cachedConnector = it }
            }
        }

    private fun pcmToWav(pcm: ByteArray, sampleRate: Int): ByteArray {
        val channels = 1
        val bitsPerSample = 16
        val byteRate = sampleRate * channels * bitsPerSample / 8
        val blockAlign = channels * bitsPerSample / 8
        val buf = ByteBuffer.allocate(44 + pcm.size).order(ByteOrder.LITTLE_ENDIAN)
        buf.put("RIFF".toByteArray(Charsets.US_ASCII))
        buf.putInt(36 + pcm.size)
        buf.put("WAVE".toByteArray(Charsets.US_ASCII))
        buf.put("fmt ".toByteArray(Charsets.US_ASCII))
        buf.putInt(16)
        buf.putShort(1)
        buf.putShort(channels.toShort())
        buf.putInt(sampleRate)
        buf.putInt(byteRate)
        buf.putShort(blockAlign.toShort())
        buf.putShort(bitsPerSample.toShort())
        buf.put("data".toByteArray(Charsets.US_ASCII))
        buf.putInt(pcm.size)
        buf.put(pcm)
        return buf.array()
    }

    override fun onCleared() {
        super.onCleared()
        _isRecording.value = false
    }
}
