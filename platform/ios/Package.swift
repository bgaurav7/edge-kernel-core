// swift-tools-version: 6.0

import PackageDescription

// One .binaryTarget per xcframework produced by platform/ios/CMakeLists.txt
// target `build_xcframeworks` (names must stay in sync).
// Order: CortexKernel (full Gluecodium) first — same “main” role as Android :CortexKernel.
let xcframeworkTargets: [Target] = [
    .binaryTarget(name: "CortexKernelXC", path: "XCFrameworks/CortexKernel.xcframework"),
    .binaryTarget(name: "CortexKernelGreeterXC", path: "XCFrameworks/CortexKernelGreeter.xcframework"),
    .binaryTarget(name: "CortexKernelConnectorsLiteRTXC", path: "XCFrameworks/CortexKernelConnectorsLiteRT.xcframework"),
]

let package = Package(
    name: "CortexKernel",
    platforms: [.iOS(.v15)],
    products: [
        // Kernel first: owns Gluecodium COMMON + Kernel Lime (matches Android artifact ordering).
        .library(
            name: "CortexKernel",
            targets: ["CortexKernel"]
        ),
        .library(
            name: "CortexKernelGreeter",
            targets: ["CortexKernelGreeter"]
        ),
        .library(
            name: "CortexKernelConnectorsLiteRT",
            targets: ["CortexKernelConnectorsLiteRT"]
        ),
    ],
    targets: xcframeworkTargets + [
        .target(
            name: "CortexKernel",
            dependencies: [
                "CortexKernelXC",
            ],
            path: "Sources/CortexKernel"
        ),
        .target(
            name: "CortexKernelGreeter",
            dependencies: [
                "CortexKernel",
                "CortexKernelGreeterXC",
            ],
            path: "Sources/CortexKernelGreeter"
        ),
        .target(
            name: "CortexKernelConnectorsLiteRT",
            dependencies: [
                "CortexKernel",
                "CortexKernelConnectorsLiteRTXC",
            ],
            path: "Sources/CortexKernelConnectorsLiteRT"
        ),
    ]
)
