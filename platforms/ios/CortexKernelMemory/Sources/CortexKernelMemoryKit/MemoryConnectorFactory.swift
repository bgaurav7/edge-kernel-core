@_exported import CortexKernelMemory
import Foundation

/// Creates in-memory [Memory] clients. On iOS, native code is linked via the xcframework — no manual load step.
public enum MemoryConnectorFactory {
    private nonisolated(unsafe) static var clients: [String: Memory] = [:]
    private static let lock = NSLock()

    /// No-op on iOS (frameworks are linked at build time). Provided for API parity with Android.
    public static func ensureNativeLibrariesLoaded() {}

    /// Returns a shared [Memory] client for `name`.
    public static func memory(name: String) -> Memory {
        lock.lock()
        defer { lock.unlock() }
        if let existing = clients[name] { return existing }
        let client = Memory(name: name)
        clients[name] = client
        return client
    }
}
