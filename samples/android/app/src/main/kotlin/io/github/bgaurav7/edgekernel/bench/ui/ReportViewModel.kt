package io.github.bgaurav7.edgekernel.bench.ui

import android.app.Application
import android.content.Context
import android.content.Intent
import androidx.core.content.FileProvider
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import io.github.bgaurav7.edgekernel.bench.harness.AppSettings
import io.github.bgaurav7.edgekernel.bench.harness.ReportStore
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import org.json.JSONObject
import java.io.File

data class ReportEntry(
    val name: String,
    val status: String,
    val durationMs: Long,
    val suite: String,
    val extra: Map<String, String> = emptyMap(),
    val message: String? = null
) {
    val passed: Boolean get() = status == "passed"
    val stepLabel: String get() = name.substringAfterLast('·').trim()
}

data class ReportUiState(
    val entries: List<ReportEntry> = emptyList(),
    val passed: Int = 0,
    val failed: Int = 0,
    val elapsedMs: Long = 0L,
    val files: List<File> = emptyList(),
    val currentFile: File? = null,
    val loading: Boolean = false,
    val error: String? = null,
    val timestampedReports: Boolean = false
)

class ReportViewModel(application: Application) : AndroidViewModel(application) {

    private val _state = MutableStateFlow(ReportUiState())
    val state: StateFlow<ReportUiState> = _state.asStateFlow()

    private val settings = AppSettings(application)

    init {
        _state.update { it.copy(timestampedReports = settings.timestampedReports) }
        loadLatest()
    }

    fun loadLatest() {
        val ctx: Context = getApplication()
        viewModelScope.launch(Dispatchers.IO) {
            val files = ReportStore.list(ctx)
            _state.update { it.copy(files = files) }
            val latest = files.firstOrNull() ?: return@launch
            loadFileInternal(latest)
        }
    }

    fun loadFile(file: File) {
        viewModelScope.launch(Dispatchers.IO) { loadFileInternal(file) }
    }

    fun deleteFile(file: File) {
        val ctx: Context = getApplication()
        ReportStore.delete(file)
        val files = ReportStore.list(ctx)
        _state.update { s ->
            if (s.currentFile == file)
                s.copy(files = files, currentFile = null, entries = emptyList(), passed = 0, failed = 0)
            else
                s.copy(files = files)
        }
        if (_state.value.currentFile == null && files.isNotEmpty()) {
            viewModelScope.launch(Dispatchers.IO) { loadFileInternal(files.first()) }
        }
    }

    fun deleteAll() {
        val ctx: Context = getApplication()
        ReportStore.deleteAll(ctx)
        _state.update { ReportUiState(timestampedReports = settings.timestampedReports) }
    }

    fun setTimestamped(value: Boolean) {
        settings.timestampedReports = value
        _state.update { it.copy(timestampedReports = value) }
    }

    fun export(context: Context) {
        val file = _state.value.currentFile ?: return
        if (!file.exists()) return
        val uri = FileProvider.getUriForFile(context, "${context.packageName}.fileprovider", file)
        val intent = Intent(Intent.ACTION_SEND).apply {
            type = "application/json"
            putExtra(Intent.EXTRA_STREAM, uri)
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
        context.startActivity(Intent.createChooser(intent, "Export report"))
    }

    private fun loadFileInternal(file: File) {
        _state.update { it.copy(loading = true, error = null) }
        val result = runCatching { parse(file) }
        val ctx: Context = getApplication()
        val files = ReportStore.list(ctx)
        result.fold(
            onSuccess = { p ->
                _state.update { it.copy(
                    entries = p.entries, passed = p.passed, failed = p.failed,
                    elapsedMs = p.elapsedMs, files = files,
                    currentFile = file, loading = false
                )}
            },
            onFailure = { e ->
                _state.update { it.copy(loading = false, error = e.message, files = files) }
            }
        )
    }

    private data class ParsedReport(
        val entries: List<ReportEntry>,
        val passed: Int,
        val failed: Int,
        val elapsedMs: Long
    )

    private fun parse(file: File): ParsedReport {
        val root    = JSONObject(file.readText())
        val results = root.getJSONObject("results")
        val summary = results.getJSONObject("summary")
        val tests   = results.getJSONArray("tests")

        val passed  = summary.optInt("passed", 0)
        val failed  = summary.optInt("failed", 0)
        val elapsed = summary.optLong("stop", 0) - summary.optLong("start", 0)

        val entries = (0 until tests.length()).map { i ->
            val t    = tests.getJSONObject(i)
            val exj  = t.optJSONObject("extra")
            val extra = buildMap<String, String> {
                exj?.keys()?.forEach { k -> put(k, exj.opt(k)?.toString() ?: "") }
            }
            ReportEntry(
                name       = t.optString("name"),
                status     = t.optString("status", "failed"),
                durationMs = t.optLong("duration", 0),
                suite      = t.optString("suite"),
                extra      = extra,
                message    = t.optString("message").takeIf { it.isNotEmpty() }
            )
        }
        return ParsedReport(entries, passed, failed, elapsed)
    }
}
