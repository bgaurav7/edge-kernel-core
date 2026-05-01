package com.cortexswarm.cortexkernel.demo.ui.chat

import android.annotation.SuppressLint
import android.app.Application
import android.media.AudioFormat
import android.media.AudioRecord
import android.media.MediaRecorder
import android.os.Handler
import android.os.Looper
import android.util.Log
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.LiveData
import androidx.lifecycle.MutableLiveData
import java.io.ByteArrayOutputStream
import java.io.OutputStream
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmAccelerator
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmChatCompletion
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmSettings
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatMessage
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatRole
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPart
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPartType
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ExecutionSettings
import com.cortexswarm.com.cortexswarm.cortexkernel.core.FinishReason
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ToolDefinition
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ToolParameter
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ToolParameterType
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ToolResult
import com.cortexswarm.cortexkernel.demo.ui.home.SampleModelPaths
import java.io.File
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicReference
import kotlin.random.Random

private const val TAG = "ToolsDemo"

data class ChatLine(val tag: String, val text: String)

class ChatViewModel(application: Application) : AndroidViewModel(application) {

    private val worker = Executors.newSingleThreadExecutor()
    private val connectorRef = AtomicReference<LiteRtLmChatCompletion?>(null)
    private val modelPathRef = AtomicReference<String?>(null)

    private val _toolsEnabled = MutableLiveData(true)
    val toolsEnabled: LiveData<Boolean> = _toolsEnabled

    private val _isRecording = MutableLiveData(false)
    val isRecording: LiveData<Boolean> = _isRecording

    private var audioRecord: AudioRecord? = null
    private var recordingThread: Thread? = null
    private val pcmSamples = ByteArrayOutputStream()
    @Volatile private var keepRecording = false

    private val weatherTool = ToolDefinition(
        "get_weather",
        "Get current weather conditions for a city or location.",
        listOf(
            ToolParameter("location", "City or place name, e.g. London",
                ToolParameterType.STRING, true, emptyList()),
            ToolParameter("unit", "Temperature unit: celsius or fahrenheit",
                ToolParameterType.STRING, false, listOf("celsius", "fahrenheit"))
        )
    )

    private val chatHistory = mutableListOf(
        makeTextMsg(ChatRole.SYSTEM, "You are a helpful assistant.")
    )
    private val displayLines = mutableListOf<ChatLine>()

    private val _transcript = MutableLiveData("")
    val transcript: LiveData<String> = _transcript

    private val _lines = MutableLiveData<List<ChatLine>>(emptyList())
    val lines: LiveData<List<ChatLine>> = _lines

    private val _status = MutableLiveData("")
    val status: LiveData<String> = _status

    private val _isBusy = MutableLiveData(false)
    val isBusy: LiveData<Boolean> = _isBusy

    fun modelAbsolutePath(): String =
        File(getApplication<Application>().filesDir, SampleModelPaths.LITERTLM_RELATIVE)
            .absolutePath

    fun setToolsEnabled(enabled: Boolean) {
        if (_toolsEnabled.value == enabled) return
        _toolsEnabled.value = enabled
    }

    fun refreshModelStatus() {
        val path = modelAbsolutePath()
        _status.value = if (File(path).isFile) "Ready." else "Model missing at $path."
    }

    // MARK: - Text send

    fun sendUserMessage(raw: String) {
        val text = raw.trim()
        if (text.isEmpty()) return
        val part = ContentPart(ContentPartType.TEXT, emptyMap())
        part.text = text
        enqueueMessage(ChatMessage(ChatRole.USER, listOf(part), emptyList(), emptyMap()), text)
    }

    // MARK: - Audio recording (AudioRecord → 16 kHz mono PCM → WAV file → audioUrl)

    @SuppressLint("MissingPermission")
    fun startRecording() {
        val sampleRate = 16000
        val minBuf = AudioRecord.getMinBufferSize(
            sampleRate, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT
        )
        val ar = AudioRecord(
            MediaRecorder.AudioSource.MIC, sampleRate,
            AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT, minBuf * 4
        )
        if (ar.state != AudioRecord.STATE_INITIALIZED) {
            ar.release()
            _status.value = "Mic error: AudioRecord failed to initialize"
            return
        }
        pcmSamples.reset()
        keepRecording = true
        ar.startRecording()
        audioRecord = ar
        _isRecording.value = true
        _status.value = "Recording… tap mic to stop"

        val buf = ByteArray(minBuf)
        recordingThread = Thread {
            while (keepRecording) {
                val n = ar.read(buf, 0, buf.size)
                if (n > 0) pcmSamples.write(buf, 0, n)
            }
        }.also { it.isDaemon = true; it.start() }
    }

    fun stopRecordingAndSend() {
        keepRecording = false
        val ar = audioRecord ?: return
        audioRecord = null
        _isRecording.value = false
        _status.value = "Processing audio…"

        worker.execute {
            recordingThread?.join(2000)
            recordingThread = null
            ar.stop()
            ar.release()

            val pcm = pcmSamples.toByteArray()
            if (pcm.isEmpty()) {
                _status.postValue("No audio captured")
                return@execute
            }

            val wavFile = File(getApplication<Application>().cacheDir, "ck_audio_input.wav")
            writeWavFile(wavFile, pcm, sampleRate = 16000, channels = 1, bitsPerSample = 16)

            val part = ContentPart(ContentPartType.AUDIO, emptyMap())
            part.audioUrl = wavFile.absolutePath
            val userMsg = ChatMessage(ChatRole.USER, listOf(part), emptyList(), emptyMap())

            Handler(Looper.getMainLooper()).post {
                enqueueMessage(userMsg, "[Audio]")
            }
        }
    }

    override fun onCleared() {
        super.onCleared()
        keepRecording = false
        audioRecord?.release()
        audioRecord = null
    }

    // MARK: - Shared inference dispatch

    private fun enqueueMessage(userMsg: ChatMessage, displayText: String) {
        val modelPath = modelAbsolutePath()
        if (!File(modelPath).isFile) { refreshModelStatus(); return }

        _isBusy.value = true
        _status.value = "Running on-device inference…"
        // Audio in past history causes empty responses — store a text placeholder instead
        val isAudio = userMsg.parts.firstOrNull()?.let { it.audioUrl != null || it.audioBytes != null } == true
        chatHistory.add(if (isAudio) makeTextMsg(ChatRole.USER, "[Audio]") else userMsg)
        displayLines.add(ChatLine("user", displayText))
        postLines()

        worker.execute {
            try {
                // Build request history: restore real audio for current turn
                val requestHistory = if (isAudio)
                    chatHistory.dropLast(1) + listOf(userMsg)
                else
                    chatHistory.toList()

                val connector = connectorForPath(modelPath)
                val tools = if (_toolsEnabled.value == true) listOf(weatherTool) else emptyList()
                val exec = ExecutionSettings(0.2f, 512, 0.95f, emptyList(), 1, tools)

                var iterations = 0
                val maxIterations = 5
                var done = false

                while (!done && iterations < maxIterations) {
                    iterations++
                    val result = connector.runCompletion(if (iterations == 1) requestHistory else chatHistory.toList(), exec)

                    if (result.finishReason != FinishReason.TOOL_CALL || result.toolCalls.isEmpty()) {
                        val answer = result.text.ifEmpty { "(empty response)" }
                        displayLines.add(ChatLine("assistant", answer))
                        chatHistory.add(makeTextMsg(ChatRole.ASSISTANT, answer))
                        done = true
                    } else {
                        val emptyPart = ContentPart(ContentPartType.TEXT, emptyMap())
                        chatHistory.add(
                            ChatMessage(ChatRole.ASSISTANT, listOf(emptyPart), emptyList(), result.metadata)
                        )
                        for (call in result.toolCalls) {
                            val callDesc = "${call.name}(${
                                call.arguments.entries.joinToString(", ") { "${it.key}=${it.value}" }
                            })"
                            displayLines.add(ChatLine("tool_call", callDesc))
                            postLines()

                            val resultJson = fakeWeather(call.arguments)
                            displayLines.add(ChatLine("tool_result", resultJson))
                            postLines()

                            val part = ContentPart(ContentPartType.TEXT, emptyMap())
                            chatHistory.add(
                                ChatMessage(ChatRole.TOOL, listOf(part),
                                    listOf(ToolResult(call.id, call.name, resultJson, false)), emptyMap())
                            )
                        }
                    }
                }

                if (!done) displayLines.add(ChatLine("error", "Max tool iterations reached"))
            } catch (e: Throwable) {
                Log.e(TAG, "inference failed", e)
                displayLines.add(ChatLine("error", e.message ?: "unknown error"))
            } finally {
                postLines()
                _isBusy.postValue(false)
                refreshModelStatusOnMain()
            }
        }
    }

    private fun connectorForPath(modelPath: String): LiteRtLmChatCompletion {
        val cached = connectorRef.get()
        if (cached != null && modelPathRef.get() == modelPath) return cached
        val settings = LiteRtLmSettings(modelPath)
        settings.accelerator = LiteRtLmAccelerator.AUTO
        settings.enableAudio = true
        settings.allowFallback = true
        settings.waitTimeoutSeconds = 120
        val created = LiteRtLmChatCompletion(modelPath, settings)
        modelPathRef.set(modelPath)
        connectorRef.set(created)
        return created
    }

    private fun fakeWeather(args: Map<String, String>): String {
        val location = args["location"] ?: "Unknown"
        val unit = args["unit"] ?: "celsius"
        val conditions = listOf("Sunny", "Partly cloudy", "Cloudy", "Light rain", "Clear skies", "Overcast", "Breezy")
        val baseTemps = mapOf("london" to 14, "mumbai" to 28, "new york" to 18, "tokyo" to 22, "paris" to 16)
        val baseC = baseTemps[location.lowercase()] ?: 20
        val tempC = baseC + Random.nextInt(-5, 6)
        val humidity = (55..85).random()
        val cond = conditions.random()
        val temp = if (unit == "fahrenheit") tempC * 9 / 5 + 32 else tempC
        return """{"location":"$location","temperature":"$temp","unit":"$unit","condition":"$cond","humidity":"$humidity%"}"""
    }

    private fun postLines() {
        _transcript.postValue(formatTranscript())
        _lines.postValue(displayLines.toList())
    }

    private fun refreshModelStatusOnMain() {
        val path = modelAbsolutePath()
        _status.postValue(if (File(path).isFile) "Ready." else "Model missing at $path.")
    }

    private fun formatTranscript(): String = displayLines.joinToString("\n\n") { line ->
        when (line.tag) {
            "user" -> "You: ${line.text}"
            "assistant" -> "Assistant: ${line.text}"
            "tool_call" -> "→ Calling ${line.text}"
            "tool_result" -> "← Result: ${line.text}"
            else -> "Error: ${line.text}"
        }
    }
}

private fun writeWavFile(file: File, pcm: ByteArray, sampleRate: Int, channels: Int, bitsPerSample: Int) {
    val byteRate = sampleRate * channels * bitsPerSample / 8
    val blockAlign = channels * bitsPerSample / 8
    file.outputStream().use { out ->
        out.write("RIFF".toByteArray())
        out.writeLE32(36 + pcm.size)
        out.write("WAVE".toByteArray())
        out.write("fmt ".toByteArray())
        out.writeLE32(16)
        out.writeLE16(1)            // PCM
        out.writeLE16(channels)
        out.writeLE32(sampleRate)
        out.writeLE32(byteRate)
        out.writeLE16(blockAlign)
        out.writeLE16(bitsPerSample)
        out.write("data".toByteArray())
        out.writeLE32(pcm.size)
        out.write(pcm)
    }
}

private fun OutputStream.writeLE16(v: Int) { write(v and 0xFF); write((v shr 8) and 0xFF) }
private fun OutputStream.writeLE32(v: Int) { write(v and 0xFF); write((v shr 8) and 0xFF); write((v shr 16) and 0xFF); write((v shr 24) and 0xFF) }

private fun makeTextMsg(role: ChatRole, text: String): ChatMessage {
    val part = ContentPart(ContentPartType.TEXT, emptyMap())
    part.text = text
    return ChatMessage(role, listOf(part), emptyList(), emptyMap())
}
