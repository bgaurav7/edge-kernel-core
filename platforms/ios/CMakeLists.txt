cmake_minimum_required(VERSION 3.14...3.22)

project(CortexKerneliOS LANGUAGES NONE)

# iOS xcframework assembly lives in CMake so `make platform i` / `make ios` can
# stay script-free.
set(CK_XCFRAMEWORK_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
set(CK_XCFRAMEWORK_SIM_BUILD_DIR "${CK_XCFRAMEWORK_ROOT_DIR}/build/xcframework/sim")
set(CK_XCFRAMEWORK_DEV_BUILD_DIR
    "${CK_XCFRAMEWORK_ROOT_DIR}/build/xcframework/device")
set(CK_XCFRAMEWORK_OUT_DIR "${CMAKE_CURRENT_LIST_DIR}/XCFrameworks")
set(CK_LITERTLM_SRC_DIR
    "${CK_XCFRAMEWORK_ROOT_DIR}/third_party/litert_lm/LiteRT-LM-0.10.2")
set(CK_LITERTLM_PREBUILT_IOS_DIR "${CK_LITERTLM_SRC_DIR}/prebuilt/ios_arm64")
set(CK_LITERTLM_PREBUILT_SIM_DIR "${CK_LITERTLM_SRC_DIR}/prebuilt/ios_sim_arm64")

# Enable Metal GPU delegate build for iOS. Requires LiteRT-LM Bazel build with
# GPU support and produces libLiteRtMetalAccelerator.dylib for device + sim.
# The resulting dylib must be embedded in the app as a framework so the runtime
# auto_registration.cc can dlopen it from the bundle path at startup.
option(CK_LITERTLM_IOS_METAL_GPU
       "Build Metal GPU delegate for iOS via Bazel and stage into prebuilt dirs" OFF)

add_custom_target(
  build_litertlm
  COMMAND bazel build --compilation_mode=opt --strip=always --config=ios_sim_arm64
          //runtime/engine:litert_lm_lib //runtime/engine:litert_lm_main
  COMMAND bazel build --compilation_mode=opt --strip=always --config=ios_arm64
          //runtime/engine:litert_lm_lib //runtime/engine:litert_lm_main
  WORKING_DIRECTORY "${CK_LITERTLM_SRC_DIR}")

if(CK_LITERTLM_IOS_METAL_GPU)
  message(STATUS
    "CK_LITERTLM_IOS_METAL_GPU=ON — NOTE: as of LiteRT-LM 0.10.2 the iOS "
    "prebuilt libLiteRtMetalAccelerator.dylib is packaged as a macOS x86_64 "
    "binary (wrong arch). GPU acceleration via Metal is not yet available for "
    "third-party iOS apps. This option enables the cmake infrastructure for "
    "when a correct prebuilt becomes available.")
endif()

add_custom_target(
  configure_xcframework_sim
  COMMAND
    ${CMAKE_COMMAND} -S "${CK_XCFRAMEWORK_ROOT_DIR}" -B
    "${CK_XCFRAMEWORK_SIM_BUILD_DIR}" -GXcode -DCMAKE_SYSTEM_NAME=iOS
    -DCMAKE_OSX_SYSROOT=iphonesimulator -DCMAKE_OSX_ARCHITECTURES=arm64
    -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0
    -DCMAKE_Swift_COMPILER_FORCED=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=OFF
    -DCMAKE_SUPPRESS_REGENERATION=ON
    -DCK_WITH_LITERTLM=ON
    -DCK_LITERTLM_PREBUILT=ON
    "-DCK_LITERTLM_IOS_METAL_GPU=${CK_LITERTLM_IOS_METAL_GPU}"
    -DCMAKE_XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH=NO
    -DCMAKE_XCODE_ATTRIBUTE_ENABLE_PARALLEL_BUILD=YES
    -DCMAKE_XCODE_ATTRIBUTE_PARALLELIZE_TARGETS=YES)

add_custom_target(
  configure_xcframework_device
  COMMAND
    ${CMAKE_COMMAND} -S "${CK_XCFRAMEWORK_ROOT_DIR}" -B
    "${CK_XCFRAMEWORK_DEV_BUILD_DIR}" -GXcode -DCMAKE_SYSTEM_NAME=iOS
    -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64
    -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0
    -DCMAKE_Swift_COMPILER_FORCED=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=OFF
    -DCMAKE_SUPPRESS_REGENERATION=ON
    -DCK_WITH_LITERTLM=ON
    -DCK_LITERTLM_PREBUILT=ON
    "-DCK_LITERTLM_IOS_METAL_GPU=${CK_LITERTLM_IOS_METAL_GPU}"
    -DCMAKE_XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH=NO
    -DCMAKE_XCODE_ATTRIBUTE_ENABLE_PARALLEL_BUILD=YES
    -DCMAKE_XCODE_ATTRIBUTE_PARALLELIZE_TARGETS=YES)

add_custom_target(
  build_core_sim
  COMMAND ${CMAKE_COMMAND} --build "${CK_XCFRAMEWORK_SIM_BUILD_DIR}" --config
          Release --parallel --target CortexKernelCore
  DEPENDS configure_xcframework_sim)

add_custom_target(
  build_memory_sim
  COMMAND ${CMAKE_COMMAND} --build "${CK_XCFRAMEWORK_SIM_BUILD_DIR}" --config
          Release --parallel --target CortexKernelMemory
  DEPENDS configure_xcframework_sim build_core_sim)

add_custom_target(
  build_ai_sim
  COMMAND ${CMAKE_COMMAND} --build "${CK_XCFRAMEWORK_SIM_BUILD_DIR}" --config
          Release --parallel --target CortexKernelAiLiteRtLm
  DEPENDS configure_xcframework_sim build_memory_sim build_litertlm)

add_custom_target(
  build_core_device
  COMMAND ${CMAKE_COMMAND} --build "${CK_XCFRAMEWORK_DEV_BUILD_DIR}" --config
          Release --parallel --target CortexKernelCore
  DEPENDS configure_xcframework_device)

add_custom_target(
  build_memory_device
  COMMAND ${CMAKE_COMMAND} --build "${CK_XCFRAMEWORK_DEV_BUILD_DIR}" --config
          Release --parallel --target CortexKernelMemory
  DEPENDS configure_xcframework_device build_core_device)

add_custom_target(
  build_ai_device
  COMMAND ${CMAKE_COMMAND} --build "${CK_XCFRAMEWORK_DEV_BUILD_DIR}" --config
          Release --parallel --target CortexKernelAiLiteRtLm
  DEPENDS configure_xcframework_device build_memory_device build_litertlm)

add_custom_target(
  package_cortexkernel_core_xcframework
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CK_XCFRAMEWORK_OUT_DIR}"
  COMMAND ${CMAKE_COMMAND} -E rm -rf
          "${CK_XCFRAMEWORK_OUT_DIR}/CortexKernelCore.xcframework"
  COMMAND
    xcodebuild -create-xcframework -framework
    "${CK_XCFRAMEWORK_SIM_BUILD_DIR}/src/core/Release-iphonesimulator/CortexKernelCore.framework"
    -framework
    "${CK_XCFRAMEWORK_DEV_BUILD_DIR}/src/core/Release-iphoneos/CortexKernelCore.framework"
    -output "${CK_XCFRAMEWORK_OUT_DIR}/CortexKernelCore.xcframework"
  DEPENDS build_core_sim build_core_device)

add_custom_target(
  package_cortexkernel_memory_xcframework
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CK_XCFRAMEWORK_OUT_DIR}"
  COMMAND ${CMAKE_COMMAND} -E rm -rf
          "${CK_XCFRAMEWORK_OUT_DIR}/CortexKernelMemory.xcframework"
  COMMAND
    xcodebuild -create-xcframework -framework
    "${CK_XCFRAMEWORK_SIM_BUILD_DIR}/src/memory/inmemory/Release-iphonesimulator/CortexKernelMemory.framework"
    -framework
    "${CK_XCFRAMEWORK_DEV_BUILD_DIR}/src/memory/inmemory/Release-iphoneos/CortexKernelMemory.framework"
    -output "${CK_XCFRAMEWORK_OUT_DIR}/CortexKernelMemory.xcframework"
  DEPENDS build_memory_sim build_memory_device)

add_custom_target(
  package_cortexkernel_ai_litertlm_xcframework
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CK_XCFRAMEWORK_OUT_DIR}"
  COMMAND ${CMAKE_COMMAND} -E rm -rf
          "${CK_XCFRAMEWORK_OUT_DIR}/CortexKernelAiLiteRtLm.xcframework"
  COMMAND
    xcodebuild -create-xcframework -framework
    "${CK_XCFRAMEWORK_SIM_BUILD_DIR}/src/ai/litertlm/Release-iphonesimulator/CortexKernelAiLiteRtLm.framework"
    -framework
    "${CK_XCFRAMEWORK_DEV_BUILD_DIR}/src/ai/litertlm/Release-iphoneos/CortexKernelAiLiteRtLm.framework"
    -output
    "${CK_XCFRAMEWORK_OUT_DIR}/CortexKernelAiLiteRtLm.xcframework"
  DEPENDS build_ai_sim build_ai_device)

add_custom_target(
  build_xcframeworks)
add_dependencies(
  build_xcframeworks package_cortexkernel_core_xcframework
  package_cortexkernel_memory_xcframework
  package_cortexkernel_ai_litertlm_xcframework)
