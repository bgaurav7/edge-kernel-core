import Foundation

enum ModelPathResolver {

    static var documentsURL: URL {
        FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
    }

    static func resolve(_ relativePath: String) -> String {
        documentsURL.appendingPathComponent(relativePath).path
    }

    static func exists(_ relativePath: String) -> Bool {
        FileManager.default.fileExists(atPath: resolve(relativePath))
    }

    // Returns path to a bundled test fixture file (images/audio bundled in app resources).
    static func fixtureURL(_ name: String, withExtension ext: String) -> URL? {
        Bundle.main.url(forResource: name, withExtension: ext)
    }

    static func listModels() -> [String] {
        let dir = documentsURL.appendingPathComponent("litertlm")
        let files = (try? FileManager.default.contentsOfDirectory(
            at: dir, includingPropertiesForKeys: nil)) ?? []
        let found = files
            .filter { $0.pathExtension == "litertlm" }
            .map { "litertlm/\($0.lastPathComponent)" }
            .sorted()
        return found.isEmpty ? [ModelCatalog.gemma4E2b.relativePath] : found
    }
}
