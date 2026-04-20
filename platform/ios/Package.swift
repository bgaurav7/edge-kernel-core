// swift-tools-version: 6.0

import PackageDescription

// One .binaryTarget per xcframework produced by scripts/build-ios-xcframeworks.sh (names must stay in sync).
let xcframeworkTargets: [Target] = [
    .binaryTarget(name: "CortexKernelGreeterXC", path: "XCFrameworks/CortexKernelGreeter.xcframework"),
]

let xcframeworkDependencies: [Target.Dependency] = [
    "CortexKernelGreeterXC",
]

let package = Package(
    name: "CortexKernel",
    platforms: [.iOS(.v15)],
    products: [
        .library(
            name: "CortexKernel",
            targets: ["CortexKernel"]
        ),
    ],
    targets: xcframeworkTargets + [
        .target(
            name: "CortexKernel",
            dependencies: xcframeworkDependencies,
            path: "Sources/cortexkernel"
        ),
    ]
)
