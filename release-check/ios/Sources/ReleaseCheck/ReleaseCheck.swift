import EdgeKernelCoreKit
import EdgeKernelMemoryKit
import EdgeKernelAIKit

/// Touches one symbol from each Kit so that building this fixture proves the
/// published Swift package contains its public API.
public enum ReleaseCheck {
    public static func kits() -> [String] {
        [
            String(describing: MemoryConnectorFactory.self),
            String(describing: LiteRtLmConnectorFactory.self),
        ]
    }
}
