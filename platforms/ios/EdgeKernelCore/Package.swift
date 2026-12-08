// swift-tools-version: 6.0
import PackageDescription

// Product uses a `Kit` suffix so it never shadows the xcframework Swift module `EdgeKernelCore`.
let package = Package(
    name: "EdgeKernelCore",
    platforms: [.iOS("26.2")],
    products: [
        .library(name: "EdgeKernelCoreKit", targets: ["EdgeKernelCoreKit"]),
    ],
    targets: [
        .target(
            name: "EdgeKernelCoreKit",
            dependencies: ["EdgeKernelCoreXC"],
            path: "Sources/EdgeKernelCoreKit"
        ),
        .binaryTarget(
            name: "EdgeKernelCoreXC",
            path: "../XCFrameworks/EdgeKernelCore.xcframework"
        ),
    ]
)
