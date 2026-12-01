package io.github.bgaurav7.litekernel.bench.ui

import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import io.github.bgaurav7.litekernel.bench.harness.PreflightResult
import io.github.bgaurav7.litekernel.bench.harness.ResolvedConfig
import io.github.bgaurav7.litekernel.bench.harness.BaseTest
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch

data class TestRowState(
    val test: BaseTest,
    val expanded: Boolean = false,
    val checked: Boolean = true,
    val selectedOptions: Map<String, String> = emptyMap(),
    val preflight: PreflightResult = PreflightResult.Idle
)

data class MainUiState(
    val mode: AppMode = AppMode.MANUAL,
    val rows: List<TestRowState> = emptyList(),
    val benchIterations: Int = 10,
    val benchWarmup: Int = 2
) {
    val checkedCount: Int get() = rows.count { it.checked }
    val allReady: Boolean get() =
        rows.filter { it.checked }.all { it.preflight is PreflightResult.Ready }
}

enum class AppMode { MANUAL, RUN }

class MainViewModel : ViewModel() {

    private val _state = MutableStateFlow(
        MainUiState(rows = TestRegistry.all().map { TestRowState(it) })
    )
    val state: StateFlow<MainUiState> = _state.asStateFlow()

    private val preflightJobs = mutableMapOf<String, Job>()

    fun setMode(mode: AppMode) {
        _state.update { it.copy(mode = mode) }
        if (mode == AppMode.RUN) triggerPreflightForAllChecked()
    }

    fun toggleExpand(testId: String) {
        _state.update { s ->
            val rows = s.rows.map { row ->
                if (row.test.id == testId) {
                    val nowExpanded = !row.expanded
                    if (nowExpanded) triggerPreflight(row.test)
                    row.copy(expanded = nowExpanded)
                } else row
            }
            s.copy(rows = rows)
        }
    }

    fun toggleChecked(testId: String) {
        _state.update { s ->
            s.copy(rows = s.rows.map { row ->
                if (row.test.id == testId) row.copy(checked = !row.checked) else row
            })
        }
        if (_state.value.mode == AppMode.RUN) {
            val row = _state.value.rows.firstOrNull { it.test.id == testId }
            if (row?.checked == true) triggerPreflight(row.test)
        }
    }

    fun setOption(testId: String, key: String, value: String) {
        _state.update { s ->
            s.copy(rows = s.rows.map { row ->
                if (row.test.id == testId)
                    row.copy(selectedOptions = row.selectedOptions + (key to value))
                else row
            })
        }
    }

    fun setBenchOptions(iterations: Int, warmup: Int) {
        _state.update { it.copy(benchIterations = iterations, benchWarmup = warmup) }
    }

    private fun triggerPreflightForAllChecked() {
        _state.value.rows.filter { it.checked }.forEach { triggerPreflight(it.test) }
    }

    private fun triggerPreflight(test: BaseTest) {
        preflightJobs[test.id]?.cancel()
        preflightJobs[test.id] = viewModelScope.launch(Dispatchers.IO) {
            _state.update { s ->
                s.copy(rows = s.rows.map { row ->
                    if (row.test.id == test.id)
                        row.copy(preflight = PreflightResult.Checking("Checking…"))
                    else row
                })
            }
            val config = resolvedConfig(test.id)
            val result = test.preflight(config) { progress ->
                _state.update { s ->
                    s.copy(rows = s.rows.map { row ->
                        if (row.test.id == test.id) row.copy(preflight = progress) else row
                    })
                }
            }
            _state.update { s ->
                s.copy(rows = s.rows.map { row ->
                    if (row.test.id == test.id) row.copy(preflight = result) else row
                })
            }
        }
    }

    fun resolvedConfig(testId: String): ResolvedConfig {
        val row = _state.value.rows.firstOrNull { it.test.id == testId }
        return ResolvedConfig(
            model   = row?.selectedOptions?.get("model") ?: "default",
            backend = row?.selectedOptions?.get("backend") ?: "cpu"
        )
    }
}
