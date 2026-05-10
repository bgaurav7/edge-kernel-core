package com.cortexswarm.cortexkernel.bench.ui.accuracy

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmAccelerator
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmChatCompletion
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmHistoryOverflowPolicy
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmSettings
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatMessage
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatRole
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPart
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPartType
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ExecutionSettings
import com.cortexswarm.cortexkernel.bench.harness.AppContextHolder
import com.cortexswarm.cortexkernel.bench.harness.ModelPathResolver
import com.cortexswarm.cortexkernel.bench.harness.ResolvedConfig
import com.cortexswarm.cortexkernel.bench.harness.mmlu.AnswerParser
import com.cortexswarm.cortexkernel.bench.harness.mmlu.McqPromptBuilder
import com.cortexswarm.cortexkernel.bench.harness.mmlu.MmluEntry
import com.cortexswarm.cortexkernel.bench.harness.mmlu.QuestionResult
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.json.JSONArray

@Composable
fun AccuracyScreen(config: ResolvedConfig) {
    val scope      = rememberCoroutineScope()
    val app        = AppContextHolder.app
    val scrollState = rememberScrollState()

    var isBusy       by remember { mutableStateOf(false) }
    var answered     by remember { mutableIntStateOf(0) }
    var correct      by remember { mutableIntStateOf(0) }
    var total        by remember { mutableIntStateOf(0) }
    var statusText   by remember { mutableStateOf("Press Run to start.") }
    val wrongAnswers = remember { mutableStateListOf<QuestionResult>() }

    fun resolveModelPath(): String {
        val relativePath = config.model.takeIf { it != "default" }
            ?: "litertlm/gemma-4-E2B-it.litertlm"
        return ModelPathResolver.resolve(app, relativePath)
    }

    fun loadDataset(): List<MmluEntry> {
        val json = app.assets.open("datasets/mmlu_subset.json").use { it.bufferedReader().readText() }
        val array = JSONArray(json)
        val entries = ArrayList<MmluEntry>(array.length())
        for (i in 0 until array.length()) {
            val obj = array.getJSONObject(i)
            val choicesArr = obj.getJSONArray("choices")
            val choices = ArrayList<String>(choicesArr.length())
            for (j in 0 until choicesArr.length()) {
                choices.add(choicesArr.getString(j))
            }
            entries.add(
                MmluEntry(
                    id       = obj.getString("id"),
                    subject  = obj.getString("subject"),
                    question = obj.getString("question"),
                    choices  = choices,
                    answer   = obj.getString("answer")
                )
            )
        }
        return entries
    }

    fun runBenchmark() {
        isBusy = true
        answered = 0
        correct  = 0
        total    = 0
        wrongAnswers.clear()
        statusText = "Loading dataset…"

        scope.launch(Dispatchers.IO) {
            val dataset = loadDataset()
            withContext(Dispatchers.Main) {
                total = dataset.size
                statusText = "Loading model…"
            }

            val modelPath = resolveModelPath()
            val settings  = LiteRtLmSettings(modelPath)
            settings.accelerator      = LiteRtLmAccelerator.CPU
            settings.waitTimeoutSeconds = 120
            settings.historyOverflowPolicy = LiteRtLmHistoryOverflowPolicy.STOP
            val engine = LiteRtLmChatCompletion(modelPath, settings)

            val exec = ExecutionSettings(0.0f, 32, 1.0f, emptyList(), 1, emptyList())

            for ((index, entry) in dataset.withIndex()) {
                val prompt = McqPromptBuilder.build(entry)
                val userPart = ContentPart(ContentPartType.TEXT, emptyMap()).also { it.text = prompt }
                val history = listOf(
                    ChatMessage(ChatRole.USER, listOf(userPart), emptyList(), emptyMap())
                )

                val result    = engine.runCompletion(history, exec)
                val predicted = AnswerParser.parse(result.text.trim())
                val isCorrect = predicted == entry.answer

                val qResult = QuestionResult(
                    id        = entry.id,
                    question  = entry.question,
                    expected  = entry.answer,
                    predicted = predicted,
                    correct   = isCorrect
                )

                withContext(Dispatchers.Main) {
                    answered = index + 1
                    if (isCorrect) correct++
                    val acc = if (answered > 0) correct * 100 / answered else 0
                    statusText = "Q$answered/$total — $acc% accuracy"
                    if (!isCorrect) {
                        wrongAnswers.add(qResult)
                    }
                }
            }

            withContext(Dispatchers.Main) {
                val acc = if (total > 0) correct * 100 / total else 0
                statusText = "Done — $correct/$total correct ($acc%)"
                isBusy = false
            }
        }
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        Text(
            text  = "MMLU Accuracy Benchmark",
            style = MaterialTheme.typography.titleMedium
        )

        HorizontalDivider()

        // Progress bar
        val progress = if (total > 0) answered.toFloat() / total.toFloat() else 0f
        LinearProgressIndicator(
            progress = { progress },
            modifier = Modifier.fillMaxWidth()
        )

        // Status text
        Text(
            text  = statusText,
            style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant
        )

        // Button row
        Row(
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalAlignment     = Alignment.CenterVertically
        ) {
            Button(
                onClick  = { runBenchmark() },
                enabled  = !isBusy
            ) {
                Text("Run Benchmark")
            }
            OutlinedButton(
                onClick = {
                    answered   = 0
                    correct    = 0
                    total      = 0
                    statusText = "Press Run to start."
                    wrongAnswers.clear()
                },
                enabled = !isBusy
            ) {
                Text("Reset")
            }
            if (isBusy) {
                CircularProgressIndicator(modifier = Modifier.size(20.dp), strokeWidth = 2.dp)
            }
        }

        HorizontalDivider()

        // Wrong answers list
        if (!isBusy && wrongAnswers.isNotEmpty()) {
            Text(
                text  = "Wrong answers (${wrongAnswers.size}):",
                style = MaterialTheme.typography.labelMedium
            )
            Column(
                modifier = Modifier
                    .weight(1f)
                    .verticalScroll(scrollState),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                wrongAnswers.forEach { result ->
                    Column(
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(vertical = 4.dp)
                    ) {
                        Text(
                            text  = result.question,
                            style = MaterialTheme.typography.bodySmall
                        )
                        Spacer(modifier = Modifier.height(2.dp))
                        Text(
                            text  = "Expected: ${result.expected}   Got: ${result.predicted.ifEmpty { "(none)" }}",
                            style = MaterialTheme.typography.labelSmall,
                            color = MaterialTheme.colorScheme.error
                        )
                    }
                    HorizontalDivider()
                }
            }
        } else if (!isBusy && answered > 0 && wrongAnswers.isEmpty()) {
            Text(
                text  = "All answers correct!",
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.primary
            )
        }
    }
}
