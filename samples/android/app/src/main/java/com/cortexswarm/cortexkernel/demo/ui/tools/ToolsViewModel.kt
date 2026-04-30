package com.cortexswarm.cortexkernel.demo.ui.tools

import android.app.Application
import android.util.Log
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.LiveData
import androidx.lifecycle.MutableLiveData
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

data class ToolLine(val tag: String, val text: String)

class ToolsViewModel(application: Application) : AndroidViewModel(application) {

    private val worker = Executors.newSingleThreadExecutor()
    private val connectorRef = AtomicReference<LiteRtLmChatCompletion?>(null)
    private val modelPathRef = AtomicReference<String?>(null)

    private val weatherTool = ToolDefinition(
        "get_weather",
        "Get current weather conditions for a city or location.",
        listOf(
            ToolParameter(
                "location", "City or place name, e.g. London",
                ToolParameterType.STRING, true, emptyList()
            ),
            ToolParameter(
                "unit", "Temperature unit: celsius or fahrenheit",
                ToolParameterType.STRING, false, listOf("celsius", "fahrenheit")
            )
        )
    )

    private val _toolsEnabled = MutableLiveData(true)
    val toolsEnabled: LiveData<Boolean> = _toolsEnabled

    fun setToolsEnabled(enabled: Boolean) {
        if (_toolsEnabled.value == enabled) return
        _toolsEnabled.value = enabled
    }

    // Full ChatMessage history — system message is prepended once at init.
    private val chatHistory = mutableListOf(
        makeTextMsg(ChatRole.SYSTEM, "You are a helpful assistant.")
    )
    private val displayLines = mutableListOf<ToolLine>()

    private val _transcript = MutableLiveData("")
    val transcript: LiveData<String> = _transcript

    private val _status = MutableLiveData("")
    val status: LiveData<String> = _status

    private val _isBusy = MutableLiveData(false)
    val isBusy: LiveData<Boolean> = _isBusy

    fun modelAbsolutePath(): String =
        File(getApplication<Application>().filesDir, SampleModelPaths.LITERTLM_RELATIVE)
            .absolutePath

    fun refreshModelStatus() {
        val path = modelAbsolutePath()
        _status.value = if (File(path).isFile) "Ready." else "Model missing at $path."
    }

    fun sendUserMessage(raw: String) {
        val text = raw.trim()
        if (text.isEmpty()) return
        val modelPath = modelAbsolutePath()
        if (!File(modelPath).isFile) { refreshModelStatus(); return }

        _isBusy.value = true
        _status.value = "Running on-device inference…"

        worker.execute {
            try {
                val userMsg = makeTextMsg(ChatRole.USER, text)
                chatHistory.add(userMsg)
                displayLines.add(ToolLine("user", text))
                _transcript.postValue(formatTranscript())

                val connector = connectorForPath(modelPath)
                val tools = if (_toolsEnabled.value == true) listOf(weatherTool) else emptyList()
                val exec = ExecutionSettings(0.2f, 512, 0.95f, emptyList(), 1, tools)

                // Tool calling inner loop (per LiteRT-LM docs pattern):
                // keep calling model with same tools until finishReason is not TOOL_CALL.
                var iterations = 0
                val maxIterations = 5
                var done = false

                while (!done && iterations < maxIterations) {
                    iterations++
                    val result = connector.runCompletion(chatHistory.toList(), exec)

                    if (result.finishReason != FinishReason.TOOL_CALL || result.toolCalls.isEmpty()) {
                        // Model returned text — done
                        val answer = result.text.ifEmpty { "(empty response)" }
                        displayLines.add(ToolLine("assistant", answer))
                        chatHistory.add(makeTextMsg(ChatRole.ASSISTANT, answer))
                        done = true
                    } else {
                        // Append assistant tool-call turn
                        val emptyPart = ContentPart(ContentPartType.TEXT, emptyMap())
                        val assistantToolMsg = ChatMessage(
                            ChatRole.ASSISTANT, listOf(emptyPart), emptyList(), result.metadata
                        )
                        chatHistory.add(assistantToolMsg)

                        // Execute all tool calls in this turn
                        for (call in result.toolCalls) {
                            val callDesc = "${call.name}(${call.arguments.entries
                                .joinToString(", ") { "${it.key}=${it.value}" }})"
                            displayLines.add(ToolLine("tool_call", callDesc))
                            _transcript.postValue(formatTranscript())

                            val resultJson = fakeWeather(call.arguments)
                            displayLines.add(ToolLine("tool_result", resultJson))
                            _transcript.postValue(formatTranscript())

                            val part = ContentPart(ContentPartType.TEXT, emptyMap())
                            val toolResult = ToolResult(call.id, call.name, resultJson, false)
                            val toolResultMsg = ChatMessage(
                                ChatRole.TOOL, listOf(part), listOf(toolResult), emptyMap()
                            )
                            chatHistory.add(toolResultMsg)
                        }
                        // Loop: send tool results back to model
                    }
                }

                if (!done) {
                    displayLines.add(ToolLine("error", "Max tool iterations reached"))
                }
            } catch (e: Throwable) {
                Log.e(TAG, "tool calling failed", e)
                displayLines.add(ToolLine("error", e.message ?: "unknown error"))
            } finally {
                _transcript.postValue(formatTranscript())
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
        val baseTemps = mapOf(
            "london" to 14, "mumbai" to 28, "new york" to 18,
            "tokyo" to 22, "paris" to 16
        )
        val baseC = baseTemps[location.lowercase()] ?: 20
        val tempC = baseC + Random.nextInt(-5, 6)
        val humidity = (55..85).random()
        val cond = conditions.random()
        val temp = if (unit == "fahrenheit") tempC * 9 / 5 + 32 else tempC
        return """{"location":"$location","temperature":"$temp","unit":"$unit","condition":"$cond","humidity":"$humidity%"}"""
    }

    private fun refreshModelStatusOnMain() {
        val path = modelAbsolutePath()
        _status.postValue(
            if (File(path).isFile) "Ready — try: What is the weather in London?"
            else "Model missing at $path."
        )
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

private fun makeTextMsg(role: ChatRole, text: String): ChatMessage {
    val part = ContentPart(ContentPartType.TEXT, emptyMap())
    part.text = text
    return ChatMessage(role, listOf(part), emptyList(), emptyMap())
}
