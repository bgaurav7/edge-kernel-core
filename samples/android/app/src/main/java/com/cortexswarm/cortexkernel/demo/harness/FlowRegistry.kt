package com.cortexswarm.cortexkernel.demo.harness

import com.cortexswarm.cortexkernel.demo.harness.steps.LoadModelStep
import com.cortexswarm.cortexkernel.demo.harness.steps.UnloadModelStep
import com.cortexswarm.cortexkernel.demo.harness.steps.WarmUpStep
import com.cortexswarm.cortexkernel.demo.ui.TestRegistry

object FlowRegistry {

    private val steps = mutableMapOf<String, FlowStep>()

    @Synchronized
    fun register(type: String, step: FlowStep) {
        check(type !in steps) { "FlowRegistry: duplicate registration for '$type'" }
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
