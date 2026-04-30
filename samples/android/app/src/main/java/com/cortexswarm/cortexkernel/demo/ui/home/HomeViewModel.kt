package com.cortexswarm.cortexkernel.demo.ui.home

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
import com.cortexswarm.com.cortexswarm.cortexkernel.core.StreamChunk
import com.cortexswarm.com.cortexswarm.cortexkernel.core.StreamingListener
import com.cortexswarm.com.cortexswarm.cortexkernel.core.TokenUsage
import java.io.File
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicReference

private const val TAG = "CortexKernelChat"

/** One line in the on-screen transcript (role label + text). */
data class ChatLine(val role: String, val text: String)

class HomeViewModel(application: Application) : AndroidViewModel(application) {

    private val worker = Executors.newSingleThreadExecutor()
    private val connectorRef = AtomicReference<LiteRtLmChatCompletion?>(null)
    private val modelPathRef = AtomicReference<String?>(null)

    private val linesInternal = mutableListOf<ChatLine>()

    private val _transcript = MutableLiveData<String>("")
    val transcript: LiveData<String> = _transcript

    private val _status = MutableLiveData<String>("")
    val status: LiveData<String> = _status

    private val _isBusy = MutableLiveData(false)
    val isBusy: LiveData<Boolean> = _isBusy

    fun modelAbsolutePath(): String {
        val f = File(getApplication<Application>().filesDir, SampleModelPaths.LITERTLM_RELATIVE)
        return f.absolutePath
    }

    fun refreshModelStatus() {
        val path = modelAbsolutePath()
        val exists = File(path).isFile
        _status.value =
            if (exists) {
                getApplication<Application>().getString(com.cortexswarm.cortexkernel.demo.R.string.chat_status_ready, path)
            } else {
                getApplication<Application>().getString(com.cortexswarm.cortexkernel.demo.R.string.chat_error_no_model, path)
            }
    }

    fun sendUserMessage(raw: String) {
        val text = raw.trim()
        if (text.isEmpty()) return
        val modelPath = modelAbsolutePath()
        if (!File(modelPath).isFile) {
            refreshModelStatus()
            return
        }

        _isBusy.value = true
        _status.value = getApplication<Application>().getString(
            com.cortexswarm.cortexkernel.demo.R.string.chat_status_thinking)

        worker.execute {
            try {
                linesInternal.add(ChatLine("user", text))
                // Placeholder for streaming output — updated chunk by chunk
                linesInternal.add(ChatLine("assistant", ""))
                publishTranscriptOnMain()

                val connector = connectorForPath(modelPath)
                val history = buildChatHistory(linesInternal.dropLast(1))
                val exec = ExecutionSettings(
                    0.2f, 256, 0.95f, emptyList(), 1, emptyList())

                val latch = CountDownLatch(1)
                val errorHolder = AtomicReference<String?>(null)

                connector.runCompletionStreaming(
                    history, exec,
                    object : StreamingListener {
                        // Called on LiteRT-LM internal thread — marshal to main via postValue
                        override fun onChunk(chunk: StreamChunk) {
                            val lastIdx = linesInternal.lastIndex
                            if (lastIdx >= 0 && linesInternal[lastIdx].role == "assistant") {
                                linesInternal[lastIdx] = ChatLine(
                                    "assistant",
                                    linesInternal[lastIdx].text + chunk.text)
                            }
                            _transcript.postValue(formatTranscript())
                        }

                        override fun onComplete(usage: TokenUsage?) {
                            latch.countDown()
                        }

                        override fun onError(message: String) {
                            Log.e(TAG, "streaming error: $message")
                            errorHolder.set(message)
                            latch.countDown()
                        }
                    })

                latch.await()

                val err = errorHolder.get()
                if (err != null) {
                    val lastIdx = linesInternal.lastIndex
                    if (lastIdx >= 0 && linesInternal[lastIdx].role == "assistant") {
                        linesInternal[lastIdx] = ChatLine("assistant", "Error: $err")
                    }
                } else if (linesInternal.last().text.isEmpty()) {
                    val lastIdx = linesInternal.lastIndex
                    linesInternal[lastIdx] = ChatLine("assistant",
                        "(empty response)")
                }
            } catch (e: Throwable) {
                Log.e(TAG, "runCompletionStreaming failed", e)
                linesInternal.add(ChatLine("assistant", "Error: ${e.message}"))
            } finally {
                publishTranscriptOnMain()
                _isBusy.postValue(false)
                refreshModelStatusOnMain()
            }
        }
    }

    private fun connectorForPath(modelPath: String): LiteRtLmChatCompletion {
        val cachedPath = modelPathRef.get()
        val cached = connectorRef.get()
        if (cached != null && cachedPath == modelPath) return cached
        val settings = LiteRtLmSettings(modelPath)
        settings.accelerator = LiteRtLmAccelerator.AUTO
        settings.waitTimeoutSeconds = 120
        val created = LiteRtLmChatCompletion(modelPath, settings)
        modelPathRef.set(modelPath)
        connectorRef.set(created)
        return created
    }

    private fun buildChatHistory(lines: List<ChatLine>): List<ChatMessage> {
        val out = ArrayList<ChatMessage>(lines.size)
        for (line in lines) {
            val role = when (line.role) {
                "user" -> ChatRole.USER
                "assistant" -> ChatRole.ASSISTANT
                else -> ChatRole.USER
            }
            val part = ContentPart(ContentPartType.TEXT, emptyMap())
            part.text = line.text
            out.add(ChatMessage(role, listOf(part), emptyList(), emptyMap()))
        }
        return out
    }

    private fun publishTranscriptOnMain() {
        _transcript.postValue(formatTranscript())
    }

    private fun refreshModelStatusOnMain() {
        val path = modelAbsolutePath()
        val exists = File(path).isFile
        val app = getApplication<Application>()
        _status.postValue(
            if (exists) app.getString(
                com.cortexswarm.cortexkernel.demo.R.string.chat_status_ready, path)
            else app.getString(
                com.cortexswarm.cortexkernel.demo.R.string.chat_error_no_model, path))
    }

    private fun formatTranscript(): String =
        linesInternal.joinToString(separator = "\n\n") { "${it.role}: ${it.text}" }
}
