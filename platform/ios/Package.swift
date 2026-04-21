// swift-tools-version: 6.0

import PackageDescription

// One .binaryTarget per xcframework produced by platform/ios/CMakeLists.txt
// target `build_xcframeworks` (names must stay in sync).
let xcframeworkTargets: [Target] = [
    .binaryTarget(name: "CortexKernelGreeterXC", path: "XCFrameworks/CortexKernelGreeter.xcframework"),
    .binaryTarget(name: "CortexKernelXC", path: "XCFrameworks/CortexKernel.xcframework"),
    .binaryTarget(name: "CortexKernelConnectorsLiteRTXC", path: "XCFrameworks/CortexKernelConnectorsLiteRT.xcframework"),
]

let greeterDependencies: [Target.Dependency] = [
    "CortexKernelGreeterXC",
]

let cortexKernelDependencies: [Target.Dependency] = [
    "CortexKernelGreeterXC",
    "CortexKernelXC",
]

let package = Package(
    name: "CortexKernel",
    platforms: [.iOS(.v15)],
    products: [
        .library(
            name: "CortexKernelGreeter",
            targets: ["CortexKernelGreeter"]
        ),
        .library(
            name: "CortexKernel",
            targets: ["CortexKernel"]
        ),
        .library(
            name: "CortexKernelConnectorsLiteRT",
            targets: ["CortexKernelConnectorsLiteRT"]
        ),
    ],
    targets: xcframeworkTargets + [
        .target(
            name: "CortexKernelGreeter",
            dependencies: greeterDependencies,
            path: "Sources/CortexKernelGreeter"
        ),
        .target(
            name: "CortexKernel",
            dependencies: cortexKernelDependencies,
            path: "Sources/CortexKernel"
        ),
        .target(
            name: "CortexKernelConnectorsLiteRT",
            dependencies: [
                "CortexKernelConnectorsLiteRTXC",
                "CortexKernel",
            ],
            path: "Sources/CortexKernelConnectorsLiteRT"
        ),
    ]
)
