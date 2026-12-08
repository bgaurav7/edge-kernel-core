package io.github.bgaurav7.edgekernel.releasecheck

import android.util.Log
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import io.github.bgaurav7.edgekernel.ai.litertlm.LiteRtLmConnectorFactory
import io.github.bgaurav7.edgekernel.core.ai.AiAccelerator
import io.github.bgaurav7.edgekernel.core.ai.AiSettings
import io.github.bgaurav7.edgekernel.core.ai.ChatMessage
import io.github.bgaurav7.edgekernel.core.ai.ChatRole
import io.github.bgaurav7.edgekernel.core.ai.ContentPart
import io.github.bgaurav7.edgekernel.core.ai.ContentPartType
import io.github.bgaurav7.edgekernel.core.ai.ExecutionSettings
import io.github.bgaurav7.edgekernel.core.ai.StreamingCallback
import io.github.bgaurav7.edgekernel.core.ai.StreamingChunk
import io.github.bgaurav7.edgekernel.core.ai.TokenUsage
import io.github.bgaurav7.edgekernel.core.ai.litertlm.LiteRtLm
import io.github.bgaurav7.edgekernel.core.runtime.EdgeKernelRuntime
import io.github.bgaurav7.edgekernel.core.runtime.SessionOptions
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

/** Load, generate, cancel, close, against the published artifacts and a real model. */
@RunWith(AndroidJUnit4::class)
class SmokeTest {

    private fun user(text: String) = listOf(
        ChatMessage(ChatRole.USER, listOf(ContentPart(ContentPartType.TEXT).also { it.text = text }), emptyList(), emptyMap())
    )

    private fun execution(maxTokens: Int) = ExecutionSettings(0.2f, maxTokens, 0.95f, emptyList(), 1, emptyList())

    @Test
    fun loadGenerateCancelClose() {
        // scripts/smoke-test.sh copies the model here before the run.
        val model = File(InstrumentationRegistry.getInstrumentation().targetContext.filesDir, "smoke.litertlm")
        assertTrue("no model at $model; run scripts/smoke-test.sh", model.isFile)
        LiteRtLmConnectorFactory.ensureNativeLibrariesLoaded()
        val runtime = EdgeKernelRuntime.getRuntime()
        val baseline = runtime.getActiveSessionCount()
        val session = runtime.createSession(model.path, SessionOptions())

        val settings = AiSettings(model.path).also {
            it.accelerator = AiAccelerator.CPU
            it.waitTimeoutSeconds = 600
        }
        val chat = LiteRtLm.makeChatCompletion(session, settings)

        val answer = chat.runCompletion(user("Say hello."), execution(32))
        Log.i("SMOKE", "answer: ${answer.text}")
        assertTrue("empty answer", answer.text.isNotEmpty())

        val firstChunk = CountDownLatch(1)
        val finished = CountDownLatch(1)
        var failure: String? = null
        chat.runCompletionStreaming(user("Count from 1 to 500, one number per line."), execution(1024), object : StreamingCallback {
            override fun onChunk(chunk: StreamingChunk) = firstChunk.countDown()
            override fun onComplete(usage: TokenUsage?) = finished.countDown()
            override fun onError(message: String) {
                failure = message
                finished.countDown()
            }
        })
        assertTrue("no chunk", firstChunk.await(300, TimeUnit.SECONDS))
        session.cancel()
        assertTrue("stream did not end after cancel", finished.await(60, TimeUnit.SECONDS))
        // A stream that completed or failed on its own would prove nothing about cancel.
        assertEquals("streaming cancelled", failure)

        session.close()
        assertEquals(baseline, runtime.getActiveSessionCount())
    }
}
