// FlowLoader.swift — parses + validates flow JSON from the app bundle.

import Foundation

struct FlowLoader {

    static func load(_ filename: String) throws -> Flow {
        let base = filename.hasSuffix(".json")
            ? String(filename.dropLast(5))
            : filename
        guard let url = Bundle.main.url(
            forResource: base,
            withExtension: "json",
            subdirectory: "flows"
        ) else {
            throw FlowError.fileNotFound(filename)
        }
        let data = try Data(contentsOf: url)
        let flow = try JSONDecoder().decode(Flow.self, from: data)
        try validate(flow)
        return flow
    }

    static func loadAll() throws -> [Flow] {
        guard let urls = Bundle.main.urls(
            forResourcesWithExtension: "json",
            subdirectory: "flows"
        ) else { return [] }
        return try urls.map { url in
            let data = try Data(contentsOf: url)
            let flow = try JSONDecoder().decode(Flow.self, from: data)
            try validate(flow)
            return flow
        }
    }

    private static func validate(_ flow: Flow) throws {
        let isChain   = !(flow.steps?.isEmpty ?? true)
        let isDataset = flow.dataset != nil && flow.step != nil
        let isRepeat  = flow.repeat  != nil && flow.step != nil

        guard isChain || isDataset || isRepeat else {
            throw FlowError.invalidShape(flow.flow)
        }

        var types: [String] = []
        flow.steps?.forEach { types.append($0.step) }
        if let s = flow.step { types.append(s) }

        for type_ in types {
            guard FlowRegistry.shared.isRegistered(type_) else {
                throw FlowError.unregisteredStep(flow.flow, type_)
            }
        }
    }
}

enum FlowError: Error, LocalizedError {
    case fileNotFound(String)
    case invalidShape(String)
    case unregisteredStep(String, String)

    var errorDescription: String? {
        switch self {
        case .fileNotFound(let f):
            return "Flow file not found: \(f)"
        case .invalidShape(let f):
            return "Flow '\(f)': missing steps/dataset/repeat"
        case .unregisteredStep(let f, let t):
            return "Flow '\(f)': step type '\(t)' not registered"
        }
    }
}
