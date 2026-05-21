// ToolCatalog.swift — deterministic fake tool definitions and results.

@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore

enum ToolCatalog {

    // MARK: - Definitions

    static let getWeather: ToolDefinition = {
        let location = ToolParameter(
            name: "location",
            type: .string,
            description: "City or place name, e.g. London",
            required: true,
            enumValues: []
        )
        let unit = ToolParameter(
            name: "unit",
            type: .string,
            description: "Temperature unit",
            required: false,
            enumValues: ["celsius", "fahrenheit"]
        )
        return ToolDefinition(
            name: "get_weather",
            description: "Get current weather conditions for a city or location.",
            parameters: [location, unit]
        )
    }()

    static let getTime: ToolDefinition = {
        let timezone = ToolParameter(
            name: "timezone",
            type: .string,
            description: "IANA timezone string, e.g. Europe/London",
            required: true,
            enumValues: []
        )
        return ToolDefinition(
            name: "get_time",
            description: "Get the current date and time for a given timezone.",
            parameters: [timezone]
        )
    }()

    static let definitions: [String: ToolDefinition] = [
        "get_weather": getWeather,
        "get_time":    getTime
    ]

    // MARK: - Lookup

    static func toolsFor(names: [String]) -> [ToolDefinition] {
        names.compactMap { definitions[$0.trimmingCharacters(in: .whitespaces)] }
    }

    // MARK: - Deterministic fake results

    static func fakeResult(name: String, arguments: [String: String]) -> String {
        switch name {
        case "get_weather":
            let location = arguments["location"] ?? "Unknown"
            let unit     = arguments["unit"]     ?? "celsius"
            return #"{"location":"\#(location)","temperature":"20","unit":"\#(unit)","condition":"Sunny","humidity":"65%"}"#

        case "get_time":
            let timezone = arguments["timezone"] ?? "UTC"
            return #"{"timezone":"\#(timezone)","datetime":"2025-01-01T12:00:00Z","day_of_week":"Wednesday"}"#

        default:
            return #"{"error":"Unknown tool '\#(name)'"}"#
        }
    }
}
