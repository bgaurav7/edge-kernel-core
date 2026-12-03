// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "EdgeKernelAI",
    platforms: [.iOS(.v15)],
    products: [
        .library(name: "EdgeKernelAIKit", targets: ["EdgeKernelAIKit"]),
    ],
    dependencies: [
        .package(path: "../EdgeKernelCore"),
    ],
    targets: [
        .target(
            name: "EdgeKernelAIKit",
            dependencies: [
                "EdgeKernelAIXC",
                .product(name: "EdgeKernelCoreKit", package: "EdgeKernelCore"),
            ],
            path: "Sources/EdgeKernelAIKit"
        ),
        .binaryTarget(
            name: "EdgeKernelAIXC",
            path: "../XCFrameworks/EdgeKernelAI.xcframework"
        ),
    ]
)
