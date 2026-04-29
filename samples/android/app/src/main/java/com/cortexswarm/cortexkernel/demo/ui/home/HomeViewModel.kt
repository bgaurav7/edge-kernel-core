package com.cortexswarm.cortexkernel.demo.ui.home

import android.app.Application
import android.util.Log
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.LiveData
import androidx.lifecycle.MutableLiveData
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtAccelerator
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtChatCompletion
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtSettings
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatMessage
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatRole
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPart
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPartType
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ExecutionSettings
import java.io.File
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicReference

private const val TAG = "CortexKernelChat"

/** One line in the on-screen transcript (role label + text). */
data class ChatLine(val role: String, val text: String)

class HomeViewModel(application: Application) : AndroidViewModel(application) {

    private val worker = Executors.newSingleThreadExecutor()
    private val connectorRef = AtomicReference<LiteRtChatCompletion?>(null)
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
        if (text.isEmpty()) {
            return
        }
        val modelPath = modelAbsolutePath()
        if (!File(modelPath).isFile) {
            refreshModelStatus()
            return
        }

        _isBusy.value = true
        _status.value =
            getApplication<Application>().getString(com.cortexswarm.cortexkernel.demo.R.string.chat_status_thinking)

        worker.execute {
            try {
                linesInternal.add(ChatLine("user", text))
                publishTranscriptOnMain()
                val connector = connectorForPath(modelPath)
                val history = buildChatHistory(linesInternal)
                val exec =
                    ExecutionSettings(
                        0.2f,
                        256,
                        0.95f,
                        emptyList(),
                        1,
                        emptyList(),
                    )
                val result = connector.runCompletion(history, exec)
                val out = result.text.trim()
                if (out.isEmpty()) {
                    val reason = result.finishReason.name
                    linesInternal.add(ChatLine("assistant", "(empty response; finishReason=$reason)"))
                    Log.w(TAG, "Empty completion; finishReason=$reason metadata=${result.metadata}")
                } else {
                    linesInternal.add(ChatLine("assistant", out))
                }
            } catch (e: Throwable) {
                Log.e(TAG, "runCompletion failed", e)
                linesInternal.add(ChatLine("assistant", "Error: ${e.message}"))
            } finally {
                publishTranscriptOnMain()
                _isBusy.postValue(false)
                refreshModelStatusOnMain()
            }
        }
    }

    private fun connectorForPath(modelPath: String): LiteRtChatCompletion {
        val cachedPath = modelPathRef.get()
        val cached = connectorRef.get()
        if (cached != null && cachedPath == modelPath) {
            return cached
        }
        val settings = LiteRtSettings(modelPath)
        settings.accelerator = LiteRtAccelerator.AUTO
        settings.waitTimeoutSeconds = 120
        val created = LiteRtChatCompletion(modelPath, settings)
        modelPathRef.set(modelPath)
        connectorRef.set(created)
        return created
    }

    private fun buildChatHistory(lines: List<ChatLine>): List<ChatMessage> {
        val out = ArrayList<ChatMessage>(lines.size)
        for (line in lines) {
            val role =
                when (line.role) {
                    "user" -> ChatRole.USER
                    "assistant" -> ChatRole.ASSISTANT
                    else -> ChatRole.USER
                }
            val part = ContentPart(ContentPartType.TEXT, emptyMap())
            part.text = line.text
            val msg =
                ChatMessage(
                    role,
                    listOf(part),
                    emptyList(),
                    emptyMap(),
                )
            out.add(msg)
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
            if (exists) {
                app.getString(com.cortexswarm.cortexkernel.demo.R.string.chat_status_ready, path)
            } else {
                app.getString(com.cortexswarm.cortexkernel.demo.R.string.chat_error_no_model, path)
            },
        )
    }

    private fun formatTranscript(): String =
        linesInternal.joinToString(separator = "\n\n") { line ->
            "${line.role}: ${line.text}"
        }
}
