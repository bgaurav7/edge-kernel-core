package io.github.bgaurav7.litekernel.bench.harness

import android.content.Context
import kotlinx.serialization.json.Json

class FlowLoader(private val context: Context) {

    private val json = Json { ignoreUnknownKeys = true }

    fun load(filename: String): Flow {
        val name = if (filename.endsWith(".json")) filename else "$filename.json"
        val raw  = context.assets.open("flows/$name").bufferedReader().readText()
        val flow = json.decodeFromString<Flow>(raw)
        validate(flow)
        return flow
    }

    fun loadAll(): List<Flow> {
        val names = context.assets.list("flows") ?: return emptyList()
        return names.filter { it.endsWith(".json") }.map { load(it) }
    }

    private fun validate(flow: Flow) {
        val isChain   = !flow.steps.isNullOrEmpty()
        val isDataset = flow.dataset != null && flow.step != null
        val isRepeat  = flow.repeat  != null && flow.step != null

        check(isChain || isDataset || isRepeat) {
            "Flow '${flow.flow}': missing steps/dataset/repeat"
        }

        val types = buildList {
            flow.steps?.forEach { add(it.step) }
            flow.step?.let { add(it) }
        }

        for (type in types) {
            check(FlowRegistry.isRegistered(type)) {
                "Flow '${flow.flow}': step type '$type' not registered"
            }
        }
    }
}

sealed class FlowError(message: String) : Exception(message) {
    class FileNotFound(name: String) : FlowError("Flow file not found: $name")
    class InvalidShape(name: String) : FlowError("Flow '$name': missing steps/dataset/repeat")
    class UnregisteredStep(name: String, type: String) :
        FlowError("Flow '$name': step type '$type' not registered")
}
