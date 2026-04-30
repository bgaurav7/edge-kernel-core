package com.cortexswarm.cortexkernel.demo.harness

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
            "Register it in registerAll() before running flows."
        )

    fun isRegistered(type: String): Boolean = type in steps

    fun registeredTypes(): Set<String> = steps.keys.toSet()

    fun registerAll() {
        // Empty until Epic 3 delivers step implementations.
        // Each epic adds registrations here:
        //   register("connector.send_message", SendMessageStep())
    }
}
