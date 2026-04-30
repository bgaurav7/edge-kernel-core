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
}
