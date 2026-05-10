package com.cortexswarm.cortexkernel.bench.ui.structured

import android.app.Application
import android.util.Log
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.LiveData
import androidx.lifecycle.MutableLiveData
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmAccelerator
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmChatCompletion
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmHistoryOverflowPolicy
import com.cortexswarm.com.cortexswarm.cortexkernel.ai.litertlm.LiteRtLmSettings
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatMessage
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ChatRole
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ConstrainedDecoding
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ConstraintType
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPart
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ContentPartType
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ExecutionSettings
import com.cortexswarm.cortexkernel.bench.harness.ModelPathResolver
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicReference

private const val TAG = "StructuredOutputDemo"

data class SchemaPreset(val name: String, val schema: String, val examplePrompt: String)

val SCHEMA_PRESETS = listOf(
    SchemaPreset(
        "Person",
        """{"type":"object","properties":{"name":{"type":"string"},"age":{"type":"integer"},"city":{"type":"string"}},"required":["name","age","city"]}""",
        "Give me a fictional person's name, age, and city."
    ),
    SchemaPreset(
        "Product",
        """{"type":"object","properties":{"product":{"type":"string"},"price":{"type":"number"},"in_stock":{"type":"boolean"}},"required":["product","price","in_stock"]}""",
        "Describe a laptop product with a realistic price."
    ),
    SchemaPreset(
        "Weather",
        """{"type":"object","properties":{"location":{"type":"string"},"temp_celsius":{"type":"integer"},"condition":{"type":"string"}},"required":["location","temp_celsius","condition"]}""",
        "What is the weather like in Tokyo today?"
    ),
)

private data class ConstraintTestCase(
    val name: String,
    val constraintType: ConstraintType,
    val schema: String,
    val prompt: String,
    val validate: (String) -> Pair<Boolean, String?>
)

private val TEST_CASES: List<ConstraintTestCase> = listOf(
    ConstraintTestCase(
        name = "JSON: Person object",
        constraintType = ConstraintType.JSON_SCHEMA,
        schema = """{"type":"object","properties":{"name":{"type":"string"},"age":{"type":"integer"},"city":{"type":"string"}},"required":["name","age","city"]}""",
        prompt = "Give me a fictional person's name, age, and city.",
        validate = { text ->
            try {
                val obj = JSONObject(text.trim())
                val ok = obj.has("name") && obj.has("age") && obj.has("city")
                if (ok) Pair(true, null) else Pair(false, "Missing required fields name/age/city")
            } catch (e: Exception) {
                Pair(false, "Not valid JSON: ${e.message}")
            }
        }
    ),
    ConstraintTestCase(
        name = "JSON: Enum field",
        constraintType = ConstraintType.JSON_SCHEMA,
        schema = """{"type":"object","properties":{"direction":{"type":"string","enum":["north","south","east","west"]},"steps":{"type":"integer"}},"required":["direction","steps"]}""",
        prompt = "Give me a compass direction and steps.",
        validate = { text ->
            try {
                val obj = JSONObject(text.trim())
                val direction = obj.optString("direction")
                val validDirections = listOf("north", "south", "east", "west")
                if (direction in validDirections) Pair(true, null)
                else Pair(false, "direction '$direction' not in $validDirections")
            } catch (e: Exception) {
                Pair(false, "Not valid JSON: ${e.message}")
            }
        }
    ),
    ConstraintTestCase(
        name = "JSON: additionalProperties false",
        constraintType = ConstraintType.JSON_SCHEMA,
        schema = """{"type":"object","properties":{"city":{"type":"string"},"country":{"type":"string"}},"required":["city","country"],"additionalProperties":false}""",
        prompt = "Name a capital city with city, country, population, and continent.",
        validate = { text ->
            try {
                val obj = JSONObject(text.trim())
                val keys = obj.keys().asSequence().toSet()
                val allowedKeys = setOf("city", "country")
                val extra = keys - allowedKeys
                if (extra.isEmpty()) Pair(true, null)
                else Pair(false, "Unexpected extra keys: $extra")
            } catch (e: Exception) {
                Pair(false, "Not valid JSON: ${e.message}")
            }
        }
    ),
    ConstraintTestCase(
        name = "JSON: Array minItems",
        constraintType = ConstraintType.JSON_SCHEMA,
        schema = """{"type":"array","items":{"type":"string","minLength":1},"minItems":3,"maxItems":5}""",
        prompt = "List 4 programming languages.",
        validate = { text ->
            try {
                val arr = JSONArray(text.trim())
                if (arr.length() >= 3) Pair(true, null)
                else Pair(false, "Array has ${arr.length()} items, expected >= 3")
            } catch (e: Exception) {
                Pair(false, "Not valid JSON array: ${e.message}")
            }
        }
    ),
    ConstraintTestCase(
        name = "JSON: Nested objects",
        constraintType = ConstraintType.JSON_SCHEMA,
        schema = """{"type":"object","properties":{"items":{"type":"array","items":{"type":"object","properties":{"name":{"type":"string"},"qty":{"type":"integer"}},"required":["name","qty"]},"minItems":2}},"required":["items"]}""",
        prompt = "Give me a grocery list with 2 items.",
        validate = { text ->
            try {
                val obj = JSONObject(text.trim())
                val items = obj.optJSONArray("items")
                val count = items?.length() ?: 0
                if (count >= 2) Pair(true, null)
                else Pair(false, "items array has $count entries, expected >= 2")
            } catch (e: Exception) {
                Pair(false, "Not valid JSON: ${e.message}")
            }
        }
    ),
    ConstraintTestCase(
        name = "JSON: Numeric min/max",
        constraintType = ConstraintType.JSON_SCHEMA,
        schema = """{"type":"object","properties":{"temperature":{"type":"integer","minimum":-20,"maximum":50},"unit":{"type":"string","enum":["C","F"]}},"required":["temperature","unit"]}""",
        prompt = "Temperature for a cold winter day.",
        validate = { text ->
            try {
                val obj = JSONObject(text.trim())
                val temp = obj.optInt("temperature", Int.MIN_VALUE)
                if (temp in -20..50) Pair(true, null)
                else Pair(false, "temperature $temp is outside [-20, 50]")
            } catch (e: Exception) {
                Pair(false, "Not valid JSON: ${e.message}")
            }
        }
    ),
    ConstraintTestCase(
        name = "Regex: lowercase word",
        constraintType = ConstraintType.REGEX,
        schema = "[a-z]+",
        prompt = "Say a single lowercase word.",
        validate = { text ->
            val matches = Regex("^[a-z]+$").matches(text.trim())
            if (matches) Pair(true, null)
            else Pair(false, "Output '${text.trim()}' is not a single lowercase word")
        }
    ),
    ConstraintTestCase(
        name = "Regex: phone NNN-NNNN",
        constraintType = ConstraintType.REGEX,
        schema = "[0-9]{3}-[0-9]{4}",
        prompt = "Give a 7-digit phone number NNN-NNNN.",
        validate = { text ->
            val matches = Regex("^[0-9]{3}-[0-9]{4}$").matches(text.trim())
            if (matches) Pair(true, null)
            else Pair(false, "Output '${text.trim()}' does not match NNN-NNNN format")
        }
    ),
    ConstraintTestCase(
        name = "Regex: color alternation",
        constraintType = ConstraintType.REGEX,
        schema = "red|green|blue",
        prompt = "Name a primary light color.",
        validate = { text ->
            val trimmed = text.trim()
            if (trimmed in listOf("red", "green", "blue")) Pair(true, null)
            else Pair(false, "Output '$trimmed' is not red, green, or blue")
        }
    ),
    ConstraintTestCase(
        name = "Regex: color\\s number",
        constraintType = ConstraintType.REGEX,
        schema = "(red|green|blue)\\s[0-9]{1,3}",
        prompt = "Pick a color from red/green/blue then whitespace then a number 1-999.",
        validate = { text ->
            val matches = Regex("^(red|green|blue)\\s[0-9]{1,3}$").containsMatchIn(text.trim())
            if (matches) Pair(true, null)
            else Pair(false, "Output '${text.trim()}' does not match '<color> <number>' pattern")
        }
    ),
    ConstraintTestCase(
        name = "Grammar: Lark greeting",
        constraintType = ConstraintType.GRAMMAR,
        schema = """start: greeting NAME "!"
greeting: "Hello" | "Hi" | "Hey"
NAME: /[A-Z][a-z]+/""",
        prompt = "Greet someone named Alice.",
        validate = { text ->
            val trimmed = text.trim()
            if (trimmed.isNotEmpty() && trimmed.endsWith("!")) Pair(true, null)
            else Pair(false, "Output '$trimmed' does not end with '!'")
        }
    ),
)

class StructuredOutputViewModel(application: Application) : AndroidViewModel(application) {

    private val worker = Executors.newSingleThreadExecutor()
    private val connectorRef = AtomicReference<LiteRtLmChatCompletion?>(null)
    private val modelPathRef = AtomicReference<String?>(null)

    private val _selectedModelRel = MutableStateFlow(
        ModelPathResolver.listModels(getApplication()).first()
    )
    val selectedModelRel: StateFlow<String> = _selectedModelRel

    private val _output = MutableLiveData("")
    val output: LiveData<String> = _output

    private val _status = MutableLiveData("")
    val status: LiveData<String> = _status

    private val _isBusy = MutableLiveData(false)
    val isBusy: LiveData<Boolean> = _isBusy

    private val _testOutput = MutableLiveData("")
    val testOutput: LiveData<String> = _testOutput

    private val _isTestRunning = MutableLiveData(false)
    val isTestRunning: LiveData<Boolean> = _isTestRunning

    fun modelAbsolutePath(): String =
        File(getApplication<Application>().filesDir, _selectedModelRel.value).absolutePath

    fun setModel(rel: String) {
        if (_selectedModelRel.value == rel) return
        _selectedModelRel.value = rel
        connectorRef.set(null)
        modelPathRef.set(null)
        refreshModelStatus()
    }

    fun refreshModelStatus() {
        val path = modelAbsolutePath()
        _status.value = if (File(path).isFile)
            "Ready — pick a schema and send a prompt."
        else
            "Model missing at $path. Copy .litertlm into app files directory."
    }

    fun run(prompt: String, preset: SchemaPreset) {
        val text = prompt.trim()
        if (text.isEmpty()) return
        val modelPath = modelAbsolutePath()
        if (!File(modelPath).isFile) { refreshModelStatus(); return }

        _isBusy.value = true
        _output.value = ""
        _status.value = "Running constrained decoding…"

        worker.execute {
            try {
                val connector = connectorForPath(modelPath)

                val exec = ExecutionSettings(0.2f, 256, 0.95f, emptyList(), 1, emptyList())
                exec.constrainedDecoding = ConstrainedDecoding(ConstraintType.JSON_SCHEMA, preset.schema)

                val part = ContentPart(ContentPartType.TEXT, emptyMap())
                part.text = text
                val userMsg = ChatMessage(ChatRole.USER, listOf(part), emptyList(), emptyMap())

                val result = connector.runCompletion(listOf(userMsg), exec)
                val json = result.text.ifEmpty { "(empty response)" }
                _output.postValue(json)
            } catch (e: Throwable) {
                Log.e(TAG, "constrained decoding failed", e)
                _output.postValue("Error: ${e.message}")
            } finally {
                _isBusy.postValue(false)
                refreshModelStatusOnWorker()
            }
        }
    }

    fun runTests() {
        val modelPath = modelAbsolutePath()
        if (!File(modelPath).isFile) { refreshModelStatus(); return }

        _isTestRunning.value = true
        _testOutput.value = ""
        _status.value = "Starting test suite…"

        worker.execute {
            try {
                val connector = connectorForPath(modelPath)
                val total = TEST_CASES.size
                var passed = 0
                val accumulated = StringBuilder()

                for ((index, test) in TEST_CASES.withIndex()) {
                    _status.postValue("Running ${index + 1}/$total: ${test.name}…")

                    val responseText = try {
                        val exec = ExecutionSettings(0.2f, 256, 0.95f, emptyList(), 1, emptyList())
                        exec.constrainedDecoding = ConstrainedDecoding(test.constraintType, test.schema)

                        val part = ContentPart(ContentPartType.TEXT, emptyMap())
                        part.text = test.prompt
                        val userMsg = ChatMessage(ChatRole.USER, listOf(part), emptyList(), emptyMap())

                        connector.runCompletion(listOf(userMsg), exec).text
                    } catch (e: Throwable) {
                        Log.e(TAG, "test '${test.name}' threw", e)
                        "ERROR: ${e.message}"
                    }

                    val (didPass, reason) = try {
                        test.validate(responseText)
                    } catch (e: Throwable) {
                        Pair(false, "validate() threw: ${e.message}")
                    }

                    if (didPass) passed++

                    val preview = responseText.take(120)
                    if (didPass) {
                        accumulated.append("[PASS] ${test.name}\n  → $preview\n\n")
                    } else {
                        accumulated.append("[FAIL] ${test.name}\n  → $preview\n  ✗ ${reason ?: "unknown"}\n\n")
                    }

                    _testOutput.postValue(accumulated.toString())
                }

                _status.postValue("Results: $passed/$total passed")
            } finally {
                _isTestRunning.postValue(false)
                refreshModelStatusOnWorker()
            }
        }
    }

    private fun connectorForPath(modelPath: String): LiteRtLmChatCompletion {
        val cached = connectorRef.get()
        if (cached != null && modelPathRef.get() == modelPath) return cached
        val settings = LiteRtLmSettings(modelPath)
        settings.accelerator = LiteRtLmAccelerator.AUTO
        settings.waitTimeoutSeconds = 120
        settings.historyOverflowPolicy = LiteRtLmHistoryOverflowPolicy.STOP
        val created = LiteRtLmChatCompletion(modelPath, settings)
        modelPathRef.set(modelPath)
        connectorRef.set(created)
        return created
    }

    private fun refreshModelStatusOnWorker() {
        val path = modelAbsolutePath()
        _status.postValue(
            if (File(path).isFile) "Ready — pick a schema and send a prompt."
            else "Model missing at $path."
        )
    }
}
