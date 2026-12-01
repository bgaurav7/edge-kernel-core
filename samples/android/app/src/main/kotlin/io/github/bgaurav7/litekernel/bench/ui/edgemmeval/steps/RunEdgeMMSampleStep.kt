package io.github.bgaurav7.litekernel.bench.ui.edgemmeval.steps

import io.github.bgaurav7.litekernel.bench.media.MediaContentParts
import io.github.bgaurav7.litekernel.core.ai.litertlm.LiteRtLmChatCompletion
import io.github.bgaurav7.litekernel.bench.harness.AppContextHolder
import io.github.bgaurav7.litekernel.core.ai.ChatMessage
import io.github.bgaurav7.litekernel.core.ai.ChatRole
import io.github.bgaurav7.litekernel.core.ai.ContentPart
import io.github.bgaurav7.litekernel.core.ai.ContentPartType
import io.github.bgaurav7.litekernel.core.ai.ExecutionSettings
import io.github.bgaurav7.litekernel.core.ai.JsonKeys
import io.github.bgaurav7.litekernel.core.ai.MetadataKeys
import io.github.bgaurav7.litekernel.core.ai.MetadataValues
import io.github.bgaurav7.litekernel.core.ai.FinishReason
import io.github.bgaurav7.litekernel.core.ai.ToolDefinition
import io.github.bgaurav7.litekernel.core.ai.ToolParameter
import io.github.bgaurav7.litekernel.core.ai.ToolParameterType
import io.github.bgaurav7.litekernel.bench.harness.ContextKeys
import io.github.bgaurav7.litekernel.bench.harness.EngineHolder
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowStep
import io.github.bgaurav7.litekernel.bench.harness.StepResult
import io.github.bgaurav7.litekernel.bench.ui.edgemmeval.EdgeMMEvalDataset
import io.github.bgaurav7.litekernel.bench.ui.edgemmeval.EdgeMMEvalScorer
import io.github.bgaurav7.litekernel.bench.ui.edgemmeval.EdgeMMResult
import io.github.bgaurav7.litekernel.bench.ui.edgemmeval.EdgeMMSample
import io.github.bgaurav7.litekernel.bench.ui.edgemmeval.EdgeMMToolDef
import io.github.bgaurav7.litekernel.bench.ui.edgemmeval.EdgeMMTurn
import kotlinx.coroutines.withTimeoutOrNull
import org.json.JSONArray
import org.json.JSONObject

class RunEdgeMMSampleStep : FlowStep {

    override val name = "connector.run_edgemm_sample"

    private data class InferOut(
        val text: String,
        val promptTok: Int = 0,
        val completionTok: Int = 0,
        val thinkingContent: String? = null,
    )

    override suspend fun run(ctx: FlowContext, params: Map<String, Any>): StepResult {
        val key = ctx.data[ContextKeys.ENGINE_KEY] as? String
            ?: return fail("No engine loaded — run lifecycle.load_model first")
        val engine = EngineHolder.get(key)
            ?: return fail("Engine '$key' not found in EngineHolder")
        val modelPath = ctx.data[ContextKeys.ENGINE_PATH] as? String ?: ""

        val dataset = ctx.data[ContextKeys.EDGEMM_DATASET] as? EdgeMMEvalDataset
            ?: return fail("No dataset — run dataset.load_edgemmeval first")

        @Suppress("UNCHECKED_CAST")
        val resultsList = ctx.data[ContextKeys.EDGEMM_RESULTS] as? MutableList<EdgeMMResult>
            ?: return fail("Results list missing — ensure load_edgemmeval ran")

        val exec = ExecutionSettings(0.0f, 512, 1.0f, emptyList(), 1, emptyList())
        val modelAttrs = engine.fetchModelInfo().attributes
        val visionAvailable =
            modelAttrs[MetadataKeys.VISION_AVAILABLE] == MetadataValues.VALUE_TRUE
        val audioAvailable =
            modelAttrs[MetadataKeys.AUDIO_AVAILABLE] == MetadataValues.VALUE_TRUE

        for (sample in dataset.entries) {
            val t0         = System.currentTimeMillis()
            var output     = ""
            var skipped    = false
            var skipReason: String? = null

            when {
                sample.needsImage && !visionAvailable -> {
                    skipped    = true
                    skipReason = "vision_not_supported"
                }
                sample.needsAudio && !audioAvailable -> {
                    skipped    = true
                    skipReason = "audio_not_supported"
                }
            }

            var inferOut = InferOut("")
            if (!skipped) {
                inferOut = try {
                    when (sample.modality) {
                        "text"              -> runText(sample, engine, exec)
                        "structured_output" -> runStructuredOutput(sample, engine, exec)
                        "tool_call"         -> runToolCall(sample, engine)
                        "multiturn"         -> runMultiTurn(sample, engine, exec, modelPath)
                        "combination"       -> runMultiTurn(sample, engine, exec, modelPath)
                        "image" -> {
                            val out = runImage(sample, modelPath)
                            if (out.text.startsWith("__SKIP_")) { skipped = true; skipReason = out.text.removePrefix("__SKIP_") }
                            out
                        }
                        "audio" -> {
                            val out = runAudio(sample, modelPath)
                            if (out.text.startsWith("__SKIP_")) { skipped = true; skipReason = out.text.removePrefix("__SKIP_") }
                            out
                        }
                        else -> runText(sample, engine, exec)
                    }
                } catch (e: Exception) {
                    InferOut("__ERROR__: ${e.message}")
                }
                output = inferOut.text
            }

            val durationMs  = (System.currentTimeMillis() - t0).toDouble()
            val (score, passed, metric) =
                if (skipped) Triple(0.0, false, "skipped")
                else EdgeMMEvalScorer.score(sample, output)

            resultsList.add(
                EdgeMMResult(
                    sample           = sample,
                    output           = output,
                    score            = score,
                    passed           = passed,
                    metric           = metric,
                    durationMs       = durationMs,
                    skipped          = skipped,
                    skipReason       = skipReason,
                    promptTokens     = if (skipped) 0 else inferOut.promptTok,
                    completionTokens = if (skipped) 0 else inferOut.completionTok,
                    thinkingContent  = if (skipped) null else inferOut.thinkingContent,
                )
            )
        }

        val scored  = resultsList.count { !it.skipped }
        val correct = resultsList.count { it.passed && !it.skipped }
        return StepResult(
            stepName   = "run_edgemm_sample",
            stepType   = name,
            durationMs = 0.0,
            passed     = true,
            metadata   = mapOf(
                "total"   to dataset.size,
                "scored"  to scored,
                "passed"  to correct,
                "skipped" to resultsList.count { it.skipped },
            )
        )
    }

    private suspend fun runText(
        sample: EdgeMMSample,
        engine: LiteRtLmChatCompletion,
        exec: ExecutionSettings,
    ): InferOut {
        val prompt = sample.prompt?.takeIf { it.isNotBlank() } ?: return InferOut("")
        val userPart = ContentPart(ContentPartType.TEXT).also { it.text = prompt }
        val history  = listOf(ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap()))
        val result   = withTimeoutOrNull(30_000L) { engine.runCompletion(history, exec) }
        return result?.let {
            InferOut(it.text.trim(), it.usage?.promptTokens ?: 0, it.usage?.completionTokens ?: 0,
                it.metadata[MetadataKeys.THINKING]?.takeIf { t -> t.isNotEmpty() })
        } ?: InferOut("__TIMEOUT__")
    }

    private suspend fun runStructuredOutput(
        sample: EdgeMMSample,
        engine: LiteRtLmChatCompletion,
        exec: ExecutionSettings,
    ): InferOut {
        val prompt     = sample.prompt ?: return InferOut("")
        val ct         = sample.constraint_type ?: ""
        val constraint = sample.constraint ?: ""

        val systemHint = when (ct) {
            "JSON_SCHEMA" ->
                "Respond with valid JSON only matching this schema: $constraint. " +
                "No markdown, no explanation."
            "REGEX"       ->
                "Your response must match this pattern: $constraint. Respond only with the matching text."
            "GRAMMAR"     ->
                "Respond using ONLY tokens allowed by this grammar: $constraint. No extra words."
            else -> ""
        }

        val fullPrompt = if (systemHint.isNotBlank()) "$systemHint\n\n$prompt" else prompt
        val userPart   = ContentPart(ContentPartType.TEXT).also { it.text = fullPrompt }
        val history    = listOf(ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap()))
        val result     = withTimeoutOrNull(30_000L) { engine.runCompletion(history, exec) }
        return result?.let {
            InferOut(it.text.trim(), it.usage?.promptTokens ?: 0, it.usage?.completionTokens ?: 0,
                it.metadata[MetadataKeys.THINKING]?.takeIf { t -> t.isNotEmpty() })
        } ?: InferOut("__TIMEOUT__")
    }

    private suspend fun runMultiTurn(
        sample: EdgeMMSample,
        engine: LiteRtLmChatCompletion,
        exec: ExecutionSettings,
        modelPath: String,
    ): InferOut {
        val turns    = sample.turns ?: return runText(sample, engine, exec)
        val evalTurn = sample.eval_turn ?: turns.size

        val multiEngine: LiteRtLmChatCompletion = when {
            sample.needsImage && sample.needsAudio -> EngineHolder.loadForVisionAndAudio(modelPath)
            sample.needsImage                      -> EngineHolder.loadForVision(modelPath)
            sample.needsAudio                      -> EngineHolder.loadForAudio(modelPath)
            else                                   -> engine
        }

        val history = mutableListOf<ChatMessage>()

        for (turn in turns.sortedBy { it.turn }) {
            when (turn.role) {
                "system" -> {
                    val part = ContentPart(ContentPartType.TEXT).also { it.text = turn.content ?: "" }
                    history.add(ChatMessage(ChatRole.SYSTEM, listOf(part), emptyList(), emptyMap()))
                }
                "user" -> {
                    history.add(ChatMessage(ChatRole.USER, buildTurnParts(turn), emptyList(), emptyMap()))
                    if (turn.turn == evalTurn) {
                        val result = withTimeoutOrNull(30_000L) { multiEngine.runCompletion(history.toList(), exec) }
                        return result?.let {
                            InferOut(it.text.trim(), it.usage?.promptTokens ?: 0, it.usage?.completionTokens ?: 0,
                                it.metadata[MetadataKeys.THINKING]?.takeIf { t -> t.isNotEmpty() })
                        } ?: InferOut("__TIMEOUT__")
                    }
                }
                "assistant" -> {
                    val response: String = if (turn.content == "__PLACEHOLDER__") {
                        val result = withTimeoutOrNull(30_000L) { multiEngine.runCompletion(history.toList(), exec) }
                        result?.text?.trim() ?: "__TIMEOUT__"
                    } else {
                        turn.content ?: ""
                    }
                    val part = ContentPart(ContentPartType.TEXT).also { it.text = response }
                    history.add(ChatMessage(ChatRole.ASSISTANT, listOf(part), emptyList(), emptyMap()))
                }
                "tool" -> {
                    val part = ContentPart(ContentPartType.TEXT).also {
                        it.text = "[Tool result]: ${turn.content ?: ""}"
                    }
                    history.add(ChatMessage(ChatRole.USER, listOf(part), emptyList(), emptyMap()))
                }
            }
        }

        // evalTurn was never reached — run inference on accumulated history
        val result = withTimeoutOrNull(30_000L) { multiEngine.runCompletion(history.toList(), exec) }
        return result?.let {
            InferOut(it.text.trim(), it.usage?.promptTokens ?: 0, it.usage?.completionTokens ?: 0,
                it.metadata[MetadataKeys.THINKING]?.takeIf { t -> t.isNotEmpty() })
        } ?: InferOut("__TIMEOUT__")
    }

    private fun buildTurnParts(turn: EdgeMMTurn): List<ContentPart> {
        val parts = mutableListOf<ContentPart>()
        parts.add(ContentPart(ContentPartType.TEXT).also { it.text = turn.content ?: "" })
        val media = turn.media?.takeIf { it.isNotBlank() } ?: return parts
        return try {
            val bytes = AppContextHolder.app.assets.open("datasets/edgemmeval/$media").use { it.readBytes() }
            when (turn.media_type) {
                "image" -> parts.add(MediaContentParts.fromImageBytes(bytes))
                "audio" -> parts.add(MediaContentParts.fromAudioBytes(bytes))
            }
            parts
        } catch (e: Exception) {
            parts // media not found — continue with text only
        }
    }

    private suspend fun runImage(sample: EdgeMMSample, modelPath: String): InferOut {
        if (modelPath.isEmpty()) return InferOut("__SKIP_no_model_path")
        val fileName = sample.file_name?.takeIf { it.isNotBlank() } ?: return InferOut("__SKIP_no_file_name")
        val bytes = try {
            AppContextHolder.app.assets.open("datasets/edgemmeval/$fileName").use { it.readBytes() }
        } catch (e: Exception) {
            return InferOut("__SKIP_image_not_found")
        }
        val engine = EngineHolder.loadForVision(modelPath)
        val info   = withTimeoutOrNull(30_000L) { engine.fetchModelInfo() }
            ?: return InferOut("__SKIP_fetchModelInfo_timeout")
        if (info.attributes[MetadataKeys.VISION_AVAILABLE] != MetadataValues.VALUE_TRUE) return InferOut("__SKIP_vision_not_available")

        val prompt    = sample.prompt?.takeIf { it.isNotBlank() } ?: "Describe this image."
        val textPart  = ContentPart(ContentPartType.TEXT).also { it.text        = prompt }
        val imagePart = MediaContentParts.fromImageBytes(bytes)
        val history   = listOf(ChatMessage(ChatRole.USER, listOf(textPart, imagePart), emptyList(), emptyMap()))
        val exec      = ExecutionSettings(0.0f, 512, 1.0f, emptyList(), 1, emptyList())
        val result    = withTimeoutOrNull(30_000L) { engine.runCompletion(history, exec) }
            ?: return InferOut("__TIMEOUT__")
        return InferOut(result.text.trim(), result.usage?.promptTokens ?: 0, result.usage?.completionTokens ?: 0,
            result.metadata[MetadataKeys.THINKING]?.takeIf { it.isNotEmpty() })
    }

    private suspend fun runAudio(sample: EdgeMMSample, modelPath: String): InferOut {
        if (modelPath.isEmpty()) return InferOut("__SKIP_no_model_path")
        val fileName = sample.file_name?.takeIf { it.isNotBlank() } ?: return InferOut("__SKIP_no_file_name")
        val bytes = try {
            AppContextHolder.app.assets.open("datasets/edgemmeval/$fileName").use { it.readBytes() }
        } catch (e: Exception) {
            return InferOut("__SKIP_audio_not_found")
        }
        val engine = EngineHolder.loadForAudio(modelPath)
        val info   = withTimeoutOrNull(30_000L) { engine.fetchModelInfo() }
            ?: return InferOut("__SKIP_fetchModelInfo_timeout")
        if (info.attributes[MetadataKeys.AUDIO_AVAILABLE] != MetadataValues.VALUE_TRUE) return InferOut("__SKIP_audio_not_available")
        val prompt    = sample.prompt?.takeIf { it.isNotBlank() } ?: "Transcribe the following audio:"
        val exec      = ExecutionSettings(0.0f, 512, 1.0f, emptyList(), 1, emptyList())
        val textPart  = ContentPart(ContentPartType.TEXT).also { it.text       = prompt }
        val audioPart = MediaContentParts.fromAudioBytes(bytes)
        val history   = listOf(ChatMessage(ChatRole.USER, listOf(textPart, audioPart), emptyList(), emptyMap()))
        val result    = withTimeoutOrNull(30_000L) { engine.runCompletion(history, exec) }
            ?: return InferOut("__TIMEOUT__")
        return InferOut(result.text.trim(), result.usage?.promptTokens ?: 0, result.usage?.completionTokens ?: 0,
            result.metadata[MetadataKeys.THINKING]?.takeIf { it.isNotEmpty() })
    }

    private suspend fun runToolCall(
        sample: EdgeMMSample,
        engine: LiteRtLmChatCompletion,
    ): InferOut {
        val tools = toToolDefinitions(sample.tools ?: emptyList())
        val exec  = ExecutionSettings(0.0f, 512, 1.0f, emptyList(), 1, tools)

        // Build history: multi-turn uses scripted turns, single-turn uses prompt
        val history: List<ChatMessage> = if (sample.turns != null) {
            val evalTurn = sample.eval_turn ?: sample.turns.size
            sample.turns.sortedBy { it.turn }
                .filter { it.turn <= evalTurn }
                .map { turn ->
                    val content = if (turn.role == "tool") "[Tool result]: ${turn.content ?: ""}" else (turn.content ?: "")
                    val role    = when (turn.role) {
                        "system"    -> ChatRole.SYSTEM
                        "assistant" -> ChatRole.ASSISTANT
                        else        -> ChatRole.USER
                    }
                    val p = ContentPart(ContentPartType.TEXT).also { it.text = content }
                    ChatMessage(role, listOf(p), emptyList(), emptyMap())
                }
        } else {
            val prompt = sample.prompt?.takeIf { it.isNotBlank() } ?: return InferOut("")
            val p = ContentPart(ContentPartType.TEXT).also { it.text = prompt }
            listOf(ChatMessage(ChatRole.USER, listOf(p), emptyList(), emptyMap()))
        }

        val result = withTimeoutOrNull(30_000L) { engine.runCompletion(history, exec) }
            ?: return InferOut("__TIMEOUT__")
        val pt = result.usage?.promptTokens ?: 0
        val ct = result.usage?.completionTokens ?: 0
        val thinking = result.metadata[MetadataKeys.THINKING]?.takeIf { it.isNotEmpty() }
        if (result.finishReason != FinishReason.TOOL_CALL || result.toolCalls.isEmpty()) {
            return InferOut(result.text.trim(), pt, ct, thinking)
        }
        return try {
            val callsArr = JSONArray()
            result.toolCalls.forEach { call ->
                val fnObj = JSONObject()
                fnObj.put(JsonKeys.NAME, call.name)
                fnObj.put(JsonKeys.ARGUMENTS, JSONObject(call.arguments.toMap()))
                callsArr.put(JSONObject().apply { put(JsonKeys.FUNCTION, fnObj) })
            }
            InferOut(JSONObject().apply { put(JsonKeys.TOOL_CALLS, callsArr) }.toString(), pt, ct, thinking)
        } catch (e: Exception) {
            InferOut(result.toolCalls.firstOrNull()?.let { "__TOOL__:${it.name}" } ?: "", pt, ct, thinking)
        }
    }

    private fun toToolDefinitions(defs: List<EdgeMMToolDef>): List<ToolDefinition> =
        defs.mapNotNull { d ->
            val fn       = d.fn ?: return@mapNotNull null
            val props    = fn.parameters?.properties ?: emptyMap()
            val required = fn.parameters?.required?.toSet() ?: emptySet()
            val params   = props.map { (pname, prop) ->
                ToolParameter(pname, ToolParameterType.STRING, prop.description ?: "").also {
                    it.required = pname in required
                    it.enumValues = prop.enumValues ?: emptyList()
                }
            }
            ToolDefinition(fn.name ?: "", fn.description ?: "", params)
        }

    private fun fail(msg: String) = StepResult(
        stepName = "run_edgemm_sample", stepType = name,
        durationMs = 0.0, passed = false, error = msg
    )
}
