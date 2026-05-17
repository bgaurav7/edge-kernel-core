// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "CortexKernelAiLiteRtLm",
    platforms: [.iOS(.v15)],
    products: [
        .library(name: "CortexKernelAiLiteRtLmKit", targets: ["CortexKernelAiLiteRtLmKit"]),
    ],
    targets: [
        .target(
            name: "CortexKernelAiLiteRtLmKit",
            dependencies: ["CortexKernelAiLiteRtLmXC"],
            path: "Sources/CortexKernelAiLiteRtLmKit"
        ),
        .binaryTarget(
            name: "CortexKernelAiLiteRtLmXC",
            path: "../XCFrameworks/CortexKernelAiLiteRtLm.xcframework"
        ),
    ]
)
