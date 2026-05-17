// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "CortexKernelMemory",
    platforms: [.iOS(.v15)],
    products: [
        .library(name: "CortexKernelMemoryKit", targets: ["CortexKernelMemoryKit"]),
    ],
    targets: [
        .target(
            name: "CortexKernelMemoryKit",
            dependencies: ["CortexKernelMemoryXC"],
            path: "Sources/CortexKernelMemoryKit"
        ),
        .binaryTarget(
            name: "CortexKernelMemoryXC",
            path: "../XCFrameworks/CortexKernelMemory.xcframework"
        ),
    ]
)
