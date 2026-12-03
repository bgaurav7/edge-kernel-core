package io.github.bgaurav7.edgekernel.bench.media

import android.util.Base64
import io.github.bgaurav7.edgekernel.core.ai.ContentPart
import io.github.bgaurav7.edgekernel.core.ai.ContentPartType
import java.io.File

/**
 * Builds [ContentPart] values with base64 [ContentPart.data] + [ContentPart.mimeType]
 * for on-device inference (no in-kernel URL download).
 */
object MediaContentParts {

    fun fromText(text: String): ContentPart =
        ContentPart(ContentPartType.TEXT).also { it.text = text }

    fun fromImageBytes(bytes: ByteArray, mimeType: String = "image/jpeg"): ContentPart =
        ContentPart(ContentPartType.IMAGE).also {
            it.data = Base64.encodeToString(bytes, Base64.NO_WRAP)
            it.mimeType = mimeType
        }

    fun fromAudioBytes(bytes: ByteArray, mimeType: String = "audio/wav"): ContentPart =
        ContentPart(ContentPartType.AUDIO).also {
            it.data = Base64.encodeToString(bytes, Base64.NO_WRAP)
            it.mimeType = mimeType
        }

    fun fromImageFile(path: String, mimeType: String = "image/jpeg"): ContentPart =
        fromImageBytes(File(path).readBytes(), mimeType)

    fun fromAudioFile(path: String, mimeType: String = "audio/wav"): ContentPart =
        fromAudioBytes(File(path).readBytes(), mimeType)
}
