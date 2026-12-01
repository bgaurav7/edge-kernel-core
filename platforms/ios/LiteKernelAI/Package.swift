// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "LiteKernelAI",
    platforms: [.iOS(.v15)],
    products: [
        .library(name: "LiteKernelAIKit", targets: ["LiteKernelAIKit"]),
    ],
    dependencies: [
        .package(path: "../LiteKernelCore"),
    ],
    targets: [
        .target(
            name: "LiteKernelAIKit",
            dependencies: [
                "LiteKernelAIXC",
                .product(name: "LiteKernelCoreKit", package: "LiteKernelCore"),
            ],
            path: "Sources/LiteKernelAIKit"
        ),
        .binaryTarget(
            name: "LiteKernelAIXC",
            path: "../XCFrameworks/LiteKernelAI.xcframework"
        ),
    ]
)
