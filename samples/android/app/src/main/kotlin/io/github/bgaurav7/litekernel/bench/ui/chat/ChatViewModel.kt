package io.github.bgaurav7.litekernel.bench.ui.chat

import android.app.Application
import android.net.Uri
import android.util.Log
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.LiveData
import androidx.lifecycle.MutableLiveData
import java.io.File
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicInteger
import java.util.concurrent.atomic.AtomicReference
import kotlin.random.Random
import org.json.JSONArray
import org.json.JSONObject
import io.github.bgaurav7.litekernel.core.ai.litertlm.LiteRtLmChatCompletion
import io.github.bgaurav7.litekernel.bench.media.MediaContentParts
import io.github.bgaurav7.litekernel.core.ai.ChatMessage
import io.github.bgaurav7.litekernel.core.ai.ChatRole
import io.github.bgaurav7.litekernel.core.ai.ContentPart
import io.github.bgaurav7.litekernel.core.ai.ContentPartType
import io.github.bgaurav7.litekernel.core.ai.ExecutionSettings
import io.github.bgaurav7.litekernel.core.ai.FinishReason
import io.github.bgaurav7.litekernel.core.ai.InferenceResult
import io.github.bgaurav7.litekernel.core.ai.JsonKeys
import io.github.bgaurav7.litekernel.core.ai.MetadataKeys
import io.github.bgaurav7.litekernel.core.ai.MetadataValues
import io.github.bgaurav7.litekernel.core.ai.StreamingChunk
import io.github.bgaurav7.litekernel.core.ai.StreamingCallback
import io.github.bgaurav7.litekernel.core.ai.TokenUsage
import io.github.bgaurav7.litekernel.core.ai.ToolCall
import io.github.bgaurav7.litekernel.core.ai.ToolDefinition
import io.github.bgaurav7.litekernel.core.ai.ToolParameter
import io.github.bgaurav7.litekernel.core.ai.ToolParameterType
import io.github.bgaurav7.litekernel.core.ai.ToolResult
import io.github.bgaurav7.litekernel.core.ai.AiAccelerator
import io.github.bgaurav7.litekernel.core.ai.AiHistoryOverflowPolicy
import io.github.bgaurav7.litekernel.core.ai.AiSettings
import io.github.bgaurav7.litekernel.bench.harness.ModelPathResolver
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow

private const val TAG = "ToolsDemo"

data class ChatLine(val tag: String, val text: String, val metrics: String = "", val imageUri: Uri? = null)

class ChatViewModel(application: Application) : AndroidViewModel(application) {

    private val worker = Executors.newSingleThreadExecutor()
    private val connectorRef = AtomicReference<LiteRtLmChatCompletion?>(null)
    private val modelPathRef = AtomicReference<String?>(null)
    /** Set by [stopGeneration]; worker treats cancel as non-fatal. */
    private val userCancelled = AtomicBoolean(false)
    /** Bumped on each send and on stop — stale workers must not commit a full reply. */
    private val inferenceEpoch = AtomicInteger(0)

    private val _selectedModelRel = MutableStateFlow(
        ModelPathResolver.listModels(getApplication()).first()
    )
    val selectedModelRel: StateFlow<String> = _selectedModelRel

    private val _toolsEnabled = MutableLiveData(true)
    val toolsEnabled: LiveData<Boolean> = _toolsEnabled

    private val _thinkingEnabled = MutableLiveData(false)
    val thinkingEnabled: LiveData<Boolean> = _thinkingEnabled

    private val weatherTool = ToolDefinition(
        "get_weather",
        "Get current weather conditions for a city or location.",
        listOf(
            ToolParameter("location", ToolParameterType.STRING, "City or place name, e.g. London")
                .also { it.required = true },
            ToolParameter("unit", ToolParameterType.STRING, "Temperature unit: celsius or fahrenheit")
                .also {
                    it.required = false
                    it.enumValues = listOf("celsius", "fahrenheit")
                }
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

    private val _streamingText = MutableLiveData<String?>(null)
    val streamingText: LiveData<String?> = _streamingText

    private val _truncationNotice = MutableLiveData<String?>(null)
    val truncationNotice: LiveData<String?> = _truncationNotice

    fun modelAbsolutePath(): String =
        File(getApplication<Application>().filesDir, _selectedModelRel.value).absolutePath

    fun setModel(rel: String) {
        if (_selectedModelRel.value == rel) return
        _selectedModelRel.value = rel
        connectorRef.set(null)
        modelPathRef.set(null)
        refreshModelStatus()
    }

    /**
     * Cancel in-flight streaming. Partial text already received is kept in the UI and
     * committed to history when native cancel completes.
     */
    fun stopGeneration() {
        userCancelled.set(true)
        inferenceEpoch.incrementAndGet()
        connectorRef.get()?.cancel()
        _isBusy.postValue(false)
        // Keep streaming bubble visible until the worker commits partial text to history.
        _status.postValue("Cancelled.")
    }

    fun setToolsEnabled(enabled: Boolean) {
        if (_toolsEnabled.value == enabled) return
        _toolsEnabled.value = enabled
    }

    fun setThinkingEnabled(enabled: Boolean) {
        if (_thinkingEnabled.value == enabled) return
        _thinkingEnabled.value = enabled
    }

    fun refreshModelStatus() {
        val path = modelAbsolutePath()
        _status.value = if (File(path).isFile) "Ready." else "Model missing at $path."
    }

    // MARK: - Text / multimodal send

    fun sendUserMessage(raw: String, imageUri: Uri? = null) {
        val text = raw.trim()
        if (text.isEmpty() && imageUri == null) return

        val parts = mutableListOf<ContentPart>()
        if (text.isNotEmpty()) {
            val textPart = ContentPart(ContentPartType.TEXT)
            textPart.text = text
            parts.add(textPart)
        }
        if (imageUri != null) {
            try {
                val bytes = getApplication<Application>().contentResolver
                    .openInputStream(imageUri)?.use { it.readBytes() }
                if (bytes != null) {
                    parts.add(MediaContentParts.fromImageBytes(bytes))
                }
            } catch (e: Exception) {
                Log.e(TAG, "Failed to read image for chat", e)
            }
        }

        enqueueMessage(
            ChatMessage(ChatRole.USER, parts, emptyList(), emptyMap()),
            text,
            imageUri
        )
    }

    // MARK: - Shared inference dispatch

    private fun enqueueMessage(userMsg: ChatMessage, displayText: String, imageUri: Uri? = null) {
        val modelPath = modelAbsolutePath()
        if (!File(modelPath).isFile) { refreshModelStatus(); return }

        _isBusy.value = true
        _truncationNotice.value = null
        _status.value = "Running on-device inference…"

        // Store text-only placeholder in history for image messages — same pattern as audio.
        // Re-sending raw image bytes every turn causes "less images than expected" errors
        // because the C++ prompt counts ALL image slots across all messages.
        val hasImage = userMsg.parts.any { it.type == ContentPartType.IMAGE }
        val historyMsg = if (hasImage) {
            val textPart = userMsg.parts.firstOrNull { it.type == ContentPartType.TEXT }
                ?: ContentPart(ContentPartType.TEXT).also { it.text = "[Image]" }
            ChatMessage(ChatRole.USER, listOf(textPart), emptyList(), emptyMap())
        } else userMsg

        chatHistory.add(historyMsg)
        displayLines.add(ChatLine("user", displayText, imageUri = imageUri))
        postLines()

        worker.execute {
            val epoch = inferenceEpoch.incrementAndGet()
            userCancelled.set(false)
            try {
                // Restore the real message (with image bytes) as the last entry for this request.
                val requestHistory = if (hasImage) {
                    chatHistory.dropLast(1) + listOf(userMsg)
                } else {
                    chatHistory.toList()
                }

                val connector = connectorForPath(modelPath)
                val tools = if (_toolsEnabled.value == true) listOf(weatherTool) else emptyList()
                val exec = ExecutionSettings(0.2f, 512, 0.95f, emptyList(), 1, tools)
                exec.enableThinking = _thinkingEnabled.value == true

                var iterations = 0
                val maxIterations = 5
                var done = false

                while (!done && iterations < maxIterations) {
                    iterations++
                    // Iteration 1: stream for responsive UX.
                    // Iterations 2+: blocking completion avoids "streaming already in progress"
                    // race where the chunk-callback unblocks Kotlin before C++ Phase 3 clears
                    // streaming_active_, causing the next runCompletionStreaming to fail.
                    val (result, iterMetrics) = if (iterations == 1) {
                        runStreaming(connector, requestHistory, exec)
                    } else {
                        val r = connector.runCompletion(chatHistory.toList(), exec)
                        if (r.finishReason == FinishReason.OTHER) {
                            throw RuntimeException(r.metadata[MetadataKeys.ERROR] ?: "inference failed")
                        }
                        Pair(r, "")
                    }

                    if (!shouldApplyInferenceResult(epoch, result)) {
                        done = true
                        continue
                    }

                    if (result.finishReason == FinishReason.CANCELLED) {
                        commitAssistantTurn(result, iterMetrics)
                        done = true
                        continue
                    }

                    if (result.finishReason != FinishReason.TOOL_CALL || result.toolCalls.isEmpty()) {
                        val answer = result.text.ifEmpty { "(empty response)" }
                        commitAssistantTurn(
                            InferenceResult(answer, result.finishReason, emptyList(), result.metadata),
                            iterMetrics,
                        )
                        if (result.metadata[MetadataKeys.TRUNCATED] == MetadataValues.VALUE_TRUE) {
                            _truncationNotice.postValue(
                                "Context trimmed to fit the model window (older turns removed).",
                            )
                        }
                        done = true
                    } else {
                        val emptyPart = ContentPart(ContentPartType.TEXT)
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

                            val part = ContentPart(ContentPartType.TEXT)
                            chatHistory.add(
                                ChatMessage(ChatRole.TOOL, listOf(part),
                                    listOf(ToolResult(call.id, call.name, resultJson, false)), emptyMap())
                            )
                        }
                    }
                }

                if (!done) displayLines.add(ChatLine("error", "Max tool iterations reached"))
            } catch (e: Throwable) {
                if (isStreamingCancelled(e)) {
                    if (epoch == inferenceEpoch.get()) {
                        commitAssistantTurn(
                            InferenceResult(
                                _streamingText.value.orEmpty(),
                                FinishReason.CANCELLED,
                                emptyList(),
                                emptyMap(),
                            ),
                            "",
                        )
                    }
                    return@execute
                }
                if (epoch != inferenceEpoch.get()) return@execute
                Log.e(TAG, "inference failed", e)
                displayLines.add(ChatLine("error", e.message ?: "unknown error"))
            } finally {
                _streamingText.postValue(null)
                postLines()
                if (epoch == inferenceEpoch.get()) {
                    _isBusy.postValue(false)
                    refreshModelStatusOnMain()
                }
            }
        }
    }

    private fun runStreaming(
        connector: LiteRtLmChatCompletion,
        history: List<ChatMessage>,
        exec: ExecutionSettings
    ): Pair<InferenceResult, String> {
        data class ToolCallAccum(var id: String, var name: String, val args: StringBuilder)

        val textBuilder = StringBuilder()
        val toolCallMap = mutableMapOf<Int, ToolCallAccum>()
        var lastFinishReason: FinishReason? = null
        var lastMetadata: Map<String, String> = emptyMap()
        var errorMsg: String? = null
        val latch = CountDownLatch(1)

        var firstChunkMs = 0L
        var tokenCount = 0
        var computedMetrics = ""

        connector.runCompletionStreaming(history, exec, object : StreamingCallback {
            override fun onChunk(chunk: StreamingChunk) {
                chunk.toolCallChunk?.let { tcc ->
                    val accum = toolCallMap.getOrPut(tcc.index) {
                        ToolCallAccum(tcc.id ?: "", tcc.name ?: "", StringBuilder())
                    }
                    if (tcc.id != null) accum.id = tcc.id!!
                    if (tcc.name != null) accum.name = tcc.name!!
                    accum.args.append(tcc.argumentsDelta)
                }
                if (chunk.text.isNotEmpty()) {
                    if (firstChunkMs == 0L) firstChunkMs = System.currentTimeMillis()
                    tokenCount++
                    textBuilder.append(chunk.text)
                    _streamingText.postValue(textBuilder.toString())
                }
                chunk.finishReason?.let { lastFinishReason = it }
                if (chunk.metadata.isNotEmpty()) lastMetadata = chunk.metadata
            }

            override fun onComplete(usage: TokenUsage?) {
                if (firstChunkMs > 0L) {
                    val elapsedSec = (System.currentTimeMillis() - firstChunkMs) / 1000.0
                    val tps = if (elapsedSec > 0.0) tokenCount / elapsedSec else 0.0
                    computedMetrics = String.format(java.util.Locale.US, "%d tok · %.1f tok/s", tokenCount, tps)
                }
                latch.countDown()
            }
            override fun onError(message: String) { errorMsg = message; latch.countDown() }
        })
        latch.await()

        if (userCancelled.get() || lastFinishReason == FinishReason.CANCELLED) {
            return Pair(
                InferenceResult(textBuilder.toString(), FinishReason.CANCELLED, emptyList(), lastMetadata),
                computedMetrics,
            )
        }

        errorMsg?.let { msg ->
            if (isStreamingCancelledMessage(msg)) {
                return Pair(
                    InferenceResult(textBuilder.toString(), FinishReason.CANCELLED, emptyList(), lastMetadata),
                    computedMetrics,
                )
            }
            throw RuntimeException(msg)
        }

        if (toolCallMap.isNotEmpty() && lastFinishReason == FinishReason.TOOL_CALL) {
            val sortedEntries = toolCallMap.entries.sortedBy { it.key }
            val toolCalls = sortedEntries.map { (_, acc) ->
                ToolCall(acc.id, acc.name, parseArgsJson(acc.args.toString()))
            }
            val jsonArr = JSONArray()
            for ((_, acc) in sortedEntries) {
                val fnObj = JSONObject()
                fnObj.put(JsonKeys.NAME, acc.name)
                val argsStr = acc.args.toString()
                try { fnObj.put(JsonKeys.ARGUMENTS, JSONObject(argsStr)) }
                catch (_: Exception) { fnObj.put(JsonKeys.ARGUMENTS, argsStr) }
                val tcObj = JSONObject()
                tcObj.put(JsonKeys.TYPE, JsonKeys.TYPE_VALUE_FUNCTION)
                tcObj.put(JsonKeys.ID, acc.id)
                tcObj.put(JsonKeys.FUNCTION, fnObj)
                jsonArr.put(tcObj)
            }
            val metadata = lastMetadata.toMutableMap()
            metadata[MetadataKeys.TOOL_CALLS] = jsonArr.toString()
            return Pair(InferenceResult(textBuilder.toString(), FinishReason.TOOL_CALL, toolCalls, metadata), computedMetrics)
        }

        val text = textBuilder.toString()
        val finishReason = lastFinishReason ?: if (text.isNotEmpty()) FinishReason.STOP else FinishReason.OTHER
        return Pair(InferenceResult(text, finishReason, emptyList(), lastMetadata), computedMetrics)
    }

    private fun parseArgsJson(argsStr: String): Map<String, String> {
        return try {
            val obj = JSONObject(argsStr)
            val map = mutableMapOf<String, String>()
            for (key in obj.keys()) {
                val v = obj.get(key)
                map[key] = if (v is String) v else v.toString()
            }
            map
        } catch (_: Exception) {
            if (argsStr.isNotEmpty()) mapOf("_raw" to argsStr) else emptyMap()
        }
    }

    private fun connectorForPath(modelPath: String): LiteRtLmChatCompletion {
        val cached = connectorRef.get()
        if (cached != null && modelPathRef.get() == modelPath) return cached
        val settings = AiSettings(modelPath)
        settings.accelerator = AiAccelerator.AUTO
        settings.enableVision = true
        settings.visionAccelerator = AiAccelerator.GPU
        settings.allowFallback = true
        settings.waitTimeoutSeconds = 120
        settings.historyOverflowPolicy = AiHistoryOverflowPolicy.ROLLING_WINDOW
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
            "thinking" -> "<think> ${line.text} </think>"
            "tool_call" -> "→ Calling ${line.text}"
            "tool_result" -> "← Result: ${line.text}"
            else -> "Error: ${line.text}"
        }
    }

    /** Persists a completed or partial assistant reply to the transcript and model history. */
    private fun commitAssistantTurn(result: InferenceResult, metrics: String) {
        val answer = result.text
        if (answer.isEmpty()) return
        val thinkingContent = result.metadata[MetadataKeys.THINKING]
        if (!thinkingContent.isNullOrEmpty()) {
            displayLines.add(ChatLine("thinking", thinkingContent))
        }
        displayLines.add(ChatLine("assistant", answer, metrics))
        chatHistory.add(makeTextMsg(ChatRole.ASSISTANT, answer))
        _streamingText.postValue(null)
    }

    private fun shouldApplyInferenceResult(epoch: Int, result: InferenceResult): Boolean {
        if (epoch == inferenceEpoch.get()) return true
        return result.finishReason == FinishReason.CANCELLED
    }

    private fun isStreamingCancelled(e: Throwable): Boolean =
        userCancelled.get() || isStreamingCancelledMessage(e.message)

    private fun isStreamingCancelledMessage(message: String?): Boolean =
        message != null && message.contains("streaming cancelled", ignoreCase = true)

}

private fun makeTextMsg(role: ChatRole, text: String): ChatMessage {
    val part = ContentPart(ContentPartType.TEXT)
    part.text = text
    return ChatMessage(role, listOf(part), emptyList(), emptyMap())
}
