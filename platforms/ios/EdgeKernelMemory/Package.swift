// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "EdgeKernelMemory",
    platforms: [.iOS(.v15)],
    products: [
        .library(name: "EdgeKernelMemoryKit", targets: ["EdgeKernelMemoryKit"]),
    ],
    targets: [
        .target(
            name: "EdgeKernelMemoryKit",
            dependencies: ["EdgeKernelMemoryXC"],
            path: "Sources/EdgeKernelMemoryKit"
        ),
        .binaryTarget(
            name: "EdgeKernelMemoryXC",
            path: "../XCFrameworks/EdgeKernelMemory.xcframework"
        ),
    ]
)
