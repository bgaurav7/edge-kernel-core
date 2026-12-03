package io.github.bgaurav7.edgekernel.bench.harness

import io.github.bgaurav7.edgekernel.bench.harness.steps.LoadModelStep
import io.github.bgaurav7.edgekernel.bench.harness.steps.UnloadModelStep
import io.github.bgaurav7.edgekernel.bench.harness.steps.WarmUpStep
import io.github.bgaurav7.edgekernel.bench.ui.TestRegistry

object FlowRegistry {

    private val steps = mutableMapOf<String, FlowStep>()

    @Synchronized
    fun register(type: String, step: FlowStep) {
        if (type in steps) return
        steps[type] = step
    }

    fun get(type: String): FlowStep =
        steps[type] ?: error(
            "FlowRegistry: unregistered step type '$type'. " +
            "Register it in the owning BaseTest.registerSteps() before running flows."
        )

    fun getOrNull(type: String): FlowStep? = steps[type]

    fun isRegistered(type: String): Boolean = type in steps

    fun registeredTypes(): Set<String> = steps.keys.toSet()

    fun registerAll() {
        val app = AppContextHolder.app
        // Lifecycle steps are shared by all tests
        register("lifecycle.load_model",   LoadModelStep(app))
        register("lifecycle.warm_up",      WarmUpStep(app))
        register("lifecycle.unload_model", UnloadModelStep(app))
        // Each test registers its own steps
        TestRegistry.all().forEach { it.registerSteps() }
    }
}
