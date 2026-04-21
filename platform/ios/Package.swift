// swift-tools-version: 6.0

import PackageDescription

// SPM **library product** names use a `Kit` suffix so they never match the xcframework **Swift
// module** names (`CortexKernel`, `CortexKernelGreeter`, …). Matching names produce an empty stub
// module that shadows the real framework. Add the Kit products in Xcode; in Swift source, **import
// the framework modules** (`import CortexKernel`, etc.) — those come from the linked binaries.
let package = Package(
    name: "CortexKernel",
    platforms: [.iOS(.v15)],
    products: [
        .library(
            name: "CortexKernelKit",
            targets: ["CortexKernelXC"]
        ),
        .library(
            name: "CortexKernelGreeterKit",
            targets: ["CortexKernelGreeterXC"]
        ),
        .library(
            name: "CortexKernelLiteRTKit",
            targets: ["CortexKernelConnectorsLiteRTXC"]
        ),
    ],
    targets: [
        .binaryTarget(name: "CortexKernelXC", path: "XCFrameworks/CortexKernel.xcframework"),
        .binaryTarget(name: "CortexKernelGreeterXC", path: "XCFrameworks/CortexKernelGreeter.xcframework"),
        .binaryTarget(name: "CortexKernelConnectorsLiteRTXC", path: "XCFrameworks/CortexKernelConnectorsLiteRT.xcframework"),
    ]
)
