// swift-tools-version: 6.0

import PackageDescription

// SPM **library product** names use a `Kit` suffix so they never match the xcframework **Swift
// module** names (`CortexKernelCore`, `CortexKernelMemory`, …). Matching names produce an empty stub
// module that shadows the real framework. Add the Kit products in Xcode; in Swift source, **import
// the framework modules** (`import CortexKernelCore`, etc.) — those come from the linked binaries.
let package = Package(
    name: "CortexKernel",
    platforms: [.iOS(.v15)],
    products: [
        .library(
            name: "CortexKernelCoreKit",
            targets: ["CortexKernelCoreXC"]
        ),
        .library(
            name: "CortexKernelMemoryKit",
            targets: ["CortexKernelMemoryXC"]
        ),
        .library(
            name: "CortexKernelAiLiteRtLmKit",
            targets: ["CortexKernelAiLiteRtLmXC"]
        ),
    ],
    targets: [
        .binaryTarget(name: "CortexKernelCoreXC", path: "XCFrameworks/CortexKernelCore.xcframework"),
        .binaryTarget(name: "CortexKernelMemoryXC", path: "XCFrameworks/CortexKernelMemory.xcframework"),
        .binaryTarget(name: "CortexKernelAiLiteRtLmXC", path: "XCFrameworks/CortexKernelAiLiteRtLm.xcframework"),
    ]
)
