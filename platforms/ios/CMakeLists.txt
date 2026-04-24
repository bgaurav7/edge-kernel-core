cmake_minimum_required(VERSION 3.14...3.22)

project(CortexKerneliOS LANGUAGES NONE)

# iOS xcframework assembly lives in CMake so `make platform i` / `make ios` can
# stay script-free.
set(CORTEXKERNEL_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
set(CORTEXKERNEL_SIM_BUILD_DIR "${CORTEXKERNEL_ROOT_DIR}/build/xcframework/sim")
set(CORTEXKERNEL_DEV_BUILD_DIR
    "${CORTEXKERNEL_ROOT_DIR}/build/xcframework/device")
set(CORTEXKERNEL_XCFRAMEWORK_OUT_DIR "${CMAKE_CURRENT_LIST_DIR}/XCFrameworks")

add_custom_target(
  build_xcframeworks
  COMMAND ${CMAKE_COMMAND} -E rm -rf "${CORTEXKERNEL_SIM_BUILD_DIR}"
  COMMAND ${CMAKE_COMMAND} -E rm -rf "${CORTEXKERNEL_DEV_BUILD_DIR}"
  COMMAND
    ${CMAKE_COMMAND} -S "${CORTEXKERNEL_ROOT_DIR}" -B
    "${CORTEXKERNEL_SIM_BUILD_DIR}" -GXcode -DCMAKE_SYSTEM_NAME=iOS
    -DCMAKE_OSX_SYSROOT=iphonesimulator -DCMAKE_OSX_ARCHITECTURES=arm64
    -DCMAKE_Swift_COMPILER_FORCED=ON
  COMMAND
    ${CMAKE_COMMAND} -S "${CORTEXKERNEL_ROOT_DIR}" -B
    "${CORTEXKERNEL_DEV_BUILD_DIR}" -GXcode -DCMAKE_SYSTEM_NAME=iOS
    -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64
    -DCMAKE_Swift_COMPILER_FORCED=ON
  COMMAND
    ${CMAKE_COMMAND} --build "${CORTEXKERNEL_SIM_BUILD_DIR}" --config Release
    --target CortexKernelCore --target CortexKernelMemory --target
    CortexKernelAILiteRT
  COMMAND
    ${CMAKE_COMMAND} --build "${CORTEXKERNEL_DEV_BUILD_DIR}" --config Release
    --target CortexKernelCore --target CortexKernelMemory --target
    CortexKernelAILiteRT
  COMMAND ${CMAKE_COMMAND} -E make_directory
          "${CORTEXKERNEL_XCFRAMEWORK_OUT_DIR}"
  COMMAND ${CMAKE_COMMAND} -E rm -rf
          "${CORTEXKERNEL_XCFRAMEWORK_OUT_DIR}/CortexKernelCore.xcframework"
  COMMAND
    xcodebuild -create-xcframework -framework
    "${CORTEXKERNEL_SIM_BUILD_DIR}/src/core/Release-iphonesimulator/CortexKernelCore.framework"
    -framework
    "${CORTEXKERNEL_DEV_BUILD_DIR}/src/core/Release-iphoneos/CortexKernelCore.framework"
    -output "${CORTEXKERNEL_XCFRAMEWORK_OUT_DIR}/CortexKernelCore.xcframework"
  COMMAND ${CMAKE_COMMAND} -E rm -rf
          "${CORTEXKERNEL_XCFRAMEWORK_OUT_DIR}/CortexKernelMemory.xcframework"
  COMMAND
    xcodebuild -create-xcframework -framework
    "${CORTEXKERNEL_SIM_BUILD_DIR}/src/connectors/memory/inmemory/Release-iphonesimulator/CortexKernelMemory.framework"
    -framework
    "${CORTEXKERNEL_DEV_BUILD_DIR}/src/connectors/memory/inmemory/Release-iphoneos/CortexKernelMemory.framework"
    -output
    "${CORTEXKERNEL_XCFRAMEWORK_OUT_DIR}/CortexKernelMemory.xcframework"
  COMMAND
    ${CMAKE_COMMAND} -E rm -rf
    "${CORTEXKERNEL_XCFRAMEWORK_OUT_DIR}/CortexKernelAILiteRT.xcframework"
  COMMAND
    xcodebuild -create-xcframework -framework
    "${CORTEXKERNEL_SIM_BUILD_DIR}/src/connectors/ai/litert/Release-iphonesimulator/CortexKernelAILiteRT.framework"
    -framework
    "${CORTEXKERNEL_DEV_BUILD_DIR}/src/connectors/ai/litert/Release-iphoneos/CortexKernelAILiteRT.framework"
    -output
    "${CORTEXKERNEL_XCFRAMEWORK_OUT_DIR}/CortexKernelAILiteRT.xcframework"
)
