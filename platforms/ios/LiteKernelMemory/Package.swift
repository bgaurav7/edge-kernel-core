// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "LiteKernelMemory",
    platforms: [.iOS(.v15)],
    products: [
        .library(name: "LiteKernelMemoryKit", targets: ["LiteKernelMemoryKit"]),
    ],
    targets: [
        .target(
            name: "LiteKernelMemoryKit",
            dependencies: ["LiteKernelMemoryXC"],
            path: "Sources/LiteKernelMemoryKit"
        ),
        .binaryTarget(
            name: "LiteKernelMemoryXC",
            path: "../XCFrameworks/LiteKernelMemory.xcframework"
        ),
    ]
)
