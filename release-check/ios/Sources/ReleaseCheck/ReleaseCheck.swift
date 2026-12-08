import EdgeKernelCoreKit
import EdgeKernelMemoryKit
import EdgeKernelAIKit

/// Touches one symbol from each Kit (EdgeKernelRuntime comes from the Core xcframework that EdgeKernelCoreKit re-exports) so that building this fixture proves the
/// published Swift package contains its public API.
public enum ReleaseCheck {
    public static func kits() -> [String] {
        [
            String(describing: EdgeKernelRuntime.self),
            String(describing: MemoryConnectorFactory.self),
            String(describing: LiteRtLmConnectorFactory.self),
        ]
    }
}
