// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "EdgeKernelAI",
    platforms: [.iOS("26.2")],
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
                "GemmaModelConstraintProviderXC",
                .product(name: "EdgeKernelCoreKit", package: "EdgeKernelCore"),
            ],
            path: "Sources/EdgeKernelAIKit"
        ),
        .binaryTarget(
            name: "EdgeKernelAIXC",
            path: "../XCFrameworks/EdgeKernelAI.xcframework"
        ),
        // Google's prebuilt library that EdgeKernelAI loads. Requires iOS 26.2.
        .binaryTarget(
            name: "GemmaModelConstraintProviderXC",
            path: "../XCFrameworks/GemmaModelConstraintProvider.xcframework"
        ),
    ]
)
