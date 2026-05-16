// swift-tools-version: 6.0
import PackageDescription

// Product uses a `Kit` suffix so it never shadows the xcframework Swift module `CortexKernelCore`.
let package = Package(
    name: "CortexKernelCore",
    platforms: [.iOS(.v15)],
    products: [
        .library(name: "CortexKernelCoreKit", targets: ["CortexKernelCoreXC"]),
    ],
    targets: [
        .binaryTarget(
            name: "CortexKernelCoreXC",
            path: "../XCFrameworks/CortexKernelCore.xcframework"
        ),
    ]
)
