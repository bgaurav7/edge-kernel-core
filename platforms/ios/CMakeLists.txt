cmake_minimum_required(VERSION 3.14...3.22)

project(CortexKerneliOS LANGUAGES NONE)

# iOS xcframework assembly lives in CMake so `make platform i` / `make ios` can
# stay script-free.
set(CK_XCFRAMEWORK_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
set(CK_XCFRAMEWORK_SIM_BUILD_DIR "${CK_XCFRAMEWORK_ROOT_DIR}/build/xcframework/sim")
set(CK_XCFRAMEWORK_DEV_BUILD_DIR
    "${CK_XCFRAMEWORK_ROOT_DIR}/build/xcframework/device")
set(CK_XCFRAMEWORK_OUT_DIR "${CMAKE_CURRENT_LIST_DIR}/XCFrameworks")

add_custom_target(
  build_xcframeworks
  COMMAND ${CMAKE_COMMAND} -E rm -rf "${CK_XCFRAMEWORK_SIM_BUILD_DIR}"
  COMMAND ${CMAKE_COMMAND} -E rm -rf "${CK_XCFRAMEWORK_DEV_BUILD_DIR}"
  COMMAND
    ${CMAKE_COMMAND} -S "${CK_XCFRAMEWORK_ROOT_DIR}" -B
    "${CK_XCFRAMEWORK_SIM_BUILD_DIR}" -GXcode -DCMAKE_SYSTEM_NAME=iOS
    -DCMAKE_OSX_SYSROOT=iphonesimulator -DCMAKE_OSX_ARCHITECTURES=arm64
    -DCMAKE_Swift_COMPILER_FORCED=ON
  COMMAND
    ${CMAKE_COMMAND} -S "${CK_XCFRAMEWORK_ROOT_DIR}" -B
    "${CK_XCFRAMEWORK_DEV_BUILD_DIR}" -GXcode -DCMAKE_SYSTEM_NAME=iOS
    -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64
    -DCMAKE_Swift_COMPILER_FORCED=ON
  COMMAND
    ${CMAKE_COMMAND} --build "${CK_XCFRAMEWORK_SIM_BUILD_DIR}" --config Release
    --target CortexKernelCore --target CortexKernelMemory --target
    CortexKernelAiLiteRtLm
  COMMAND
    ${CMAKE_COMMAND} --build "${CK_XCFRAMEWORK_DEV_BUILD_DIR}" --config Release
    --target CortexKernelCore --target CortexKernelMemory --target
    CortexKernelAiLiteRtLm
  COMMAND ${CMAKE_COMMAND} -E make_directory
          "${CK_XCFRAMEWORK_OUT_DIR}"
  COMMAND ${CMAKE_COMMAND} -E rm -rf
          "${CK_XCFRAMEWORK_OUT_DIR}/CortexKernelCore.xcframework"
  COMMAND
    xcodebuild -create-xcframework -framework
    "${CK_XCFRAMEWORK_SIM_BUILD_DIR}/src/core/Release-iphonesimulator/CortexKernelCore.framework"
    -framework
    "${CK_XCFRAMEWORK_DEV_BUILD_DIR}/src/core/Release-iphoneos/CortexKernelCore.framework"
    -output "${CK_XCFRAMEWORK_OUT_DIR}/CortexKernelCore.xcframework"
  COMMAND ${CMAKE_COMMAND} -E rm -rf
          "${CK_XCFRAMEWORK_OUT_DIR}/CortexKernelMemory.xcframework"
  COMMAND
    xcodebuild -create-xcframework -framework
    "${CK_XCFRAMEWORK_SIM_BUILD_DIR}/src/memory/inmemory/Release-iphonesimulator/CortexKernelMemory.framework"
    -framework
    "${CK_XCFRAMEWORK_DEV_BUILD_DIR}/src/memory/inmemory/Release-iphoneos/CortexKernelMemory.framework"
    -output "${CK_XCFRAMEWORK_OUT_DIR}/CortexKernelMemory.xcframework"
  COMMAND ${CMAKE_COMMAND} -E rm -rf
          "${CK_XCFRAMEWORK_OUT_DIR}/CortexKernelAiLiteRtLm.xcframework"
  COMMAND
    xcodebuild -create-xcframework -framework
    "${CK_XCFRAMEWORK_SIM_BUILD_DIR}/src/ai/litertlm/Release-iphonesimulator/CortexKernelAiLiteRtLm.framework"
    -framework
    "${CK_XCFRAMEWORK_DEV_BUILD_DIR}/src/ai/litertlm/Release-iphoneos/CortexKernelAiLiteRtLm.framework"
    -output
    "${CK_XCFRAMEWORK_OUT_DIR}/CortexKernelAiLiteRtLm.xcframework")
