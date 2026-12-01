package io.github.bgaurav7.litekernel.bench.ui

import android.app.Application
import android.os.SystemClock
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import io.github.bgaurav7.litekernel.bench.harness.AppSettings
import io.github.bgaurav7.litekernel.bench.harness.CtrfExporter
import io.github.bgaurav7.litekernel.bench.harness.Flow
import io.github.bgaurav7.litekernel.bench.harness.FlowContext
import io.github.bgaurav7.litekernel.bench.harness.FlowLoader
import io.github.bgaurav7.litekernel.bench.harness.FlowReport
import io.github.bgaurav7.litekernel.bench.harness.FlowRunner
import io.github.bgaurav7.litekernel.bench.harness.ResolvedConfig
import io.github.bgaurav7.litekernel.bench.harness.StepResult
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch

private fun String.toDisplayTitle(): String =
    split("_", "-").joinToString(" ") { it.replaceFirstChar(Char::uppercaseChar) }

data class StepRowState(
    val result: StepResult? = null,
    val status: StepStatus = StepStatus.WAITING,
    val expanded: Boolean = false
) {
    enum class StepStatus { WAITING, RUNNING, PASSED, FAILED }
}

data class FlowStatusUiState(
    val flowName: String = "",
    val flows: List<Flow> = emptyList(),
    val stepRows: List<StepRowState> = emptyList(),
    val elapsedMs: Long = 0L,
    val complete: Boolean = false,
    val reportReady: Boolean = false
)

class FlowStatusViewModel(
    application: Application,
    private val flowFiles: List<String>,
    private val config: ResolvedConfig
) : AndroidViewModel(application) {

    private val runner = FlowRunner()
    private val _state = MutableStateFlow(FlowStatusUiState())
    val state: StateFlow<FlowStatusUiState> = _state.asStateFlow()

    init { startRun() }

    private fun startRun() {
        viewModelScope.launch {
            runner.statusFlow.collect { result ->
                _state.update { s ->
                    val rows = s.stepRows.toMutableList()
                    val idx = rows.indexOfFirst {
                        it.status == StepRowState.StepStatus.RUNNING ||
                        it.status == StepRowState.StepStatus.WAITING
                    }
                    if (idx >= 0) {
                        rows[idx] = StepRowState(
                            result = result,
                            status = if (result.passed) StepRowState.StepStatus.PASSED
                                     else StepRowState.StepStatus.FAILED,
                            expanded = false
                        )
                        val next = idx + 1
                        if (next < rows.size && result.passed) {
                            rows[next] = rows[next].copy(
                                status = StepRowState.StepStatus.RUNNING,
                                expanded = true
                            )
                        }
                    }
                    s.copy(stepRows = rows)
                }
            }
        }

        viewModelScope.launch(Dispatchers.IO) {
            val loader = FlowLoader(getApplication())
            val flows = flowFiles.mapNotNull { file ->
                try { loader.load(file) } catch (e: Exception) {
                    android.util.Log.w("FlowStatus", "Failed to load '$file': ${e.message}")
                    null
                }
            }
            _state.update { it.copy(
                flows    = flows,
                flowName = flows.joinToString(", ") { it.flow.toDisplayTitle() }.ifEmpty { "Running…" },
                stepRows = buildInitialRows(flows)
            ) }

            val reports = flows.map { flow ->
                runner.run(flow, FlowContext(config.copy()))
            }
            val lastCtx = FlowContext(config.copy())
            val combined = FlowReport(
                flowName = flows.joinToString(", ") { it.flow },
                tag      = flows.firstOrNull()?.tag ?: "auto",
                results  = reports.flatMap { it.results },
                startMs  = reports.firstOrNull()?.startMs ?: 0.0,
                stopMs   = reports.lastOrNull()?.stopMs  ?: 0.0
            )
            val timestamped = AppSettings(getApplication()).timestampedReports
            try {
                CtrfExporter.write(combined, lastCtx, getApplication(), timestamped)
            } catch (e: Exception) {
                android.util.Log.e("CtrfExporter", "Report write failed: ${e.message}")
            }
            _state.update { it.copy(complete = true, reportReady = true) }
        }

        viewModelScope.launch {
            val start = SystemClock.elapsedRealtime()
            while (true) {
                delay(100)
                _state.update { it.copy(elapsedMs = SystemClock.elapsedRealtime() - start) }
                if (_state.value.complete) break
            }
        }
    }

    fun toggleExpand(index: Int) {
        _state.update { s ->
            val rows = s.stepRows.toMutableList()
            if (index < rows.size) {
                rows[index] = rows[index].copy(expanded = !rows[index].expanded)
            }
            s.copy(stepRows = rows)
        }
    }

    private fun buildInitialRows(flows: List<Flow>): List<StepRowState> {
        val allSteps = flows.flatMap { it.steps ?: emptyList() }
        return allSteps.mapIndexed { i, _ ->
            StepRowState(
                status   = if (i == 0) StepRowState.StepStatus.RUNNING else StepRowState.StepStatus.WAITING,
                expanded = i == 0
            )
        }
    }
}
