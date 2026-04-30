package com.cortexswarm.cortexkernel.demo.ui

import android.app.Application
import android.os.SystemClock
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.cortexswarm.cortexkernel.demo.harness.AppSettings
import com.cortexswarm.cortexkernel.demo.harness.CtrfExporter
import com.cortexswarm.cortexkernel.demo.harness.Flow
import com.cortexswarm.cortexkernel.demo.harness.FlowContext
import com.cortexswarm.cortexkernel.demo.harness.FlowReport
import com.cortexswarm.cortexkernel.demo.harness.FlowRunner
import com.cortexswarm.cortexkernel.demo.harness.ResolvedConfig
import com.cortexswarm.cortexkernel.demo.harness.StepResult
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch

data class StepRowState(
    val result: StepResult? = null,
    val status: StepStatus = StepStatus.WAITING,
    val expanded: Boolean = false
) {
    enum class StepStatus { WAITING, RUNNING, PASSED, FAILED }
}

data class FlowStatusUiState(
    val flowName: String = "",
    val stepRows: List<StepRowState> = emptyList(),
    val elapsedMs: Long = 0L,
    val complete: Boolean = false,
    val reportReady: Boolean = false
)

class FlowStatusViewModel(
    application: Application,
    private val flows: List<Flow>,
    private val config: ResolvedConfig
) : AndroidViewModel(application) {

    private val runner = FlowRunner()
    private val _state = MutableStateFlow(
        FlowStatusUiState(
            flowName = flows.firstOrNull()?.flow ?: "",
            stepRows = buildInitialRows(flows)
        )
    )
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
            val reports = flows.map { flow ->
                runner.run(flow, FlowContext(config.copy()))
            }
            val lastCtx = FlowContext(config.copy())
            val combined = FlowReport(
                flowName = flows.joinToString(", ") { it.flow },
                tag      = flows.firstOrNull()?.tag ?: "auto",
                results  = reports.flatMap { it.results },
                startMs  = reports.firstOrNull()?.startMs ?: 0.0,
                stopMs   = reports.lastOrNull()?.stopMs ?: 0.0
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
                status = if (i == 0) StepRowState.StepStatus.RUNNING else StepRowState.StepStatus.WAITING,
                expanded = i == 0
            )
        }
    }
}
