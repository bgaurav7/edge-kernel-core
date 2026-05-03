package com.cortexswarm.cortexkernel.bench.harness.tooluse

import com.cortexswarm.com.cortexswarm.cortexkernel.core.ToolDefinition
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ToolParameter
import com.cortexswarm.com.cortexswarm.cortexkernel.core.ToolParameterType

object ToolCatalog {

    private val weatherTool = ToolDefinition(
        "get_weather",
        "Get current weather conditions for a city or location.",
        listOf(
            ToolParameter(
                "location",
                "City or place name, e.g. London",
                ToolParameterType.STRING,
                true,
                emptyList()
            ),
            ToolParameter(
                "unit",
                "Temperature unit: celsius or fahrenheit",
                ToolParameterType.STRING,
                false,
                listOf("celsius", "fahrenheit")
            )
        )
    )

    private val timeTool = ToolDefinition(
        "get_time",
        "Get the current time for a specific timezone.",
        listOf(
            ToolParameter(
                "timezone",
                "Timezone name, e.g. Europe/London or America/New_York",
                ToolParameterType.STRING,
                true,
                emptyList()
            )
        )
    )

    val definitions: Map<String, ToolDefinition> = mapOf(
        "get_weather" to weatherTool,
        "get_time"    to timeTool
    )

    fun toolsFor(names: List<String>): List<ToolDefinition> =
        names.mapNotNull { definitions[it.trim()] }

    fun fakeResult(name: String, arguments: Map<String, String>): String =
        when (name) {
            "get_weather" -> {
                val location = arguments["location"] ?: "Unknown"
                val unit = arguments["unit"] ?: "celsius"
                val baseTemps = mapOf(
                    "london"   to 14,
                    "mumbai"   to 28,
                    "new york" to 18,
                    "tokyo"    to 22,
                    "paris"    to 16,
                    "berlin"   to 13,
                    "sydney"   to 21
                )
                val baseC = baseTemps[location.lowercase()] ?: 20
                val temp = if (unit == "fahrenheit") baseC * 9 / 5 + 32 else baseC
                val condition = when (location.lowercase().take(1)) {
                    "l" -> "Partly cloudy"
                    "m" -> "Sunny"
                    "n" -> "Clear skies"
                    "t" -> "Overcast"
                    "p" -> "Light rain"
                    else -> "Mostly sunny"
                }
                """{"location":"$location","temperature":$temp,"unit":"$unit","condition":"$condition","humidity":65}"""
            }
            "get_time" -> {
                val timezone = arguments["timezone"] ?: "UTC"
                val offsetMap = mapOf(
                    "Europe/London"       to "12:00",
                    "America/New_York"    to "07:00",
                    "America/Los_Angeles" to "04:00",
                    "Asia/Tokyo"          to "21:00",
                    "Asia/Kolkata"        to "17:30",
                    "Australia/Sydney"    to "23:00",
                    "UTC"                 to "12:00"
                )
                val time = offsetMap[timezone] ?: "12:00"
                """{"timezone":"$timezone","time":"$time","date":"2024-01-15"}"""
            }
            else -> """{"error":"unknown tool: $name"}"""
        }
}
