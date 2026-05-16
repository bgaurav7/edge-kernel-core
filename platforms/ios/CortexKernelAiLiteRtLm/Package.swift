// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "CortexKernelAiLiteRtLm",
    platforms: [.iOS(.v15)],
    products: [
        .library(name: "CortexKernelAiLiteRtLmKit", targets: ["CortexKernelAiLiteRtLmXC"]),
    ],
    targets: [
        .binaryTarget(
            name: "CortexKernelAiLiteRtLmXC",
            path: "../XCFrameworks/CortexKernelAiLiteRtLm.xcframework"
        ),
    ]
)
