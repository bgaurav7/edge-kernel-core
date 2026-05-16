// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "CortexKernelMemory",
    platforms: [.iOS(.v15)],
    products: [
        .library(name: "CortexKernelMemoryKit", targets: ["CortexKernelMemoryXC"]),
    ],
    targets: [
        .binaryTarget(
            name: "CortexKernelMemoryXC",
            path: "../XCFrameworks/CortexKernelMemory.xcframework"
        ),
    ]
)
