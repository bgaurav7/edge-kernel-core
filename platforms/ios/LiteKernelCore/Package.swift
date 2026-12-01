// swift-tools-version: 6.0
import PackageDescription

// Product uses a `Kit` suffix so it never shadows the xcframework Swift module `LiteKernelCore`.
let package = Package(
    name: "LiteKernelCore",
    platforms: [.iOS(.v15)],
    products: [
        .library(name: "LiteKernelCoreKit", targets: ["LiteKernelCoreXC"]),
    ],
    targets: [
        .binaryTarget(
            name: "LiteKernelCoreXC",
            path: "../XCFrameworks/LiteKernelCore.xcframework"
        ),
    ]
)
