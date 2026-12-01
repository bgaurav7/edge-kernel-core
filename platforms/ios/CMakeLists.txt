cmake_minimum_required(VERSION 3.14...3.22)

project(LiteKerneliOS LANGUAGES NONE)

# iOS xcframework assembly lives in CMake so `make platform i` / `make ios` can
# stay script-free.
set(LITEKERNEL_XCFRAMEWORK_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
set(LITEKERNEL_XCFRAMEWORK_SIM_BUILD_DIR "${LITEKERNEL_XCFRAMEWORK_ROOT_DIR}/build/xcframework/sim")
set(LITEKERNEL_XCFRAMEWORK_DEV_BUILD_DIR
    "${LITEKERNEL_XCFRAMEWORK_ROOT_DIR}/build/xcframework/device")
set(LITEKERNEL_XCFRAMEWORK_OUT_DIR "${CMAKE_CURRENT_LIST_DIR}/XCFrameworks")
set(LITEKERNEL_LITERTLM_SRC_DIR
    "${LITEKERNEL_XCFRAMEWORK_ROOT_DIR}/third_party/litert_lm/LiteRT-LM-0.11.0")
set(LITEKERNEL_LITERTLM_PREBUILT_IOS_DIR "${LITEKERNEL_LITERTLM_SRC_DIR}/prebuilt/ios_arm64")
set(LITEKERNEL_LITERTLM_PREBUILT_SIM_DIR "${LITEKERNEL_LITERTLM_SRC_DIR}/prebuilt/ios_sim_arm64")

# Enable Metal GPU delegate build for iOS. Requires LiteRT-LM Bazel build with
# GPU support and produces libLiteRtMetalAccelerator.dylib for device + sim.
# The resulting dylib must be embedded in the app as a framework so the runtime
# auto_registration.cc can dlopen it from the bundle path at startup.
option(LITEKERNEL_LITERTLM_IOS_METAL_GPU
       "Build Metal GPU delegate for iOS via Bazel and stage into prebuilt dirs" OFF)

# Stripped host-side Rust proc-macros do not load on newer macOS.
set(_litekernel_exec_rust_flag
    "--@rules_rust//rust/settings:extra_exec_rustc_flag=-Cstrip=none")

add_custom_target(
  build_litertlm
  COMMAND bazel build --compilation_mode=opt --strip=always ${_litekernel_exec_rust_flag} --config=ios_sim_arm64
          //runtime/engine:litert_lm_lib //runtime/engine:litert_lm_main
  COMMAND bazel build --compilation_mode=opt --strip=always ${_litekernel_exec_rust_flag} --config=ios_arm64
          //runtime/engine:litert_lm_lib //runtime/engine:litert_lm_main
  WORKING_DIRECTORY "${LITEKERNEL_LITERTLM_SRC_DIR}")

if(LITEKERNEL_LITERTLM_IOS_METAL_GPU)
  message(STATUS
    "LITEKERNEL_LITERTLM_IOS_METAL_GPU=ON — NOTE: as of LiteRT-LM 0.10.2 the iOS "
    "prebuilt libLiteRtMetalAccelerator.dylib is packaged as a macOS x86_64 "
    "binary (wrong arch). GPU acceleration via Metal is not yet available for "
    "third-party iOS apps. This option enables the cmake infrastructure for "
    "when a correct prebuilt becomes available.")
endif()

add_custom_target(
  configure_xcframework_sim
  COMMAND
    ${CMAKE_COMMAND} -S "${LITEKERNEL_XCFRAMEWORK_ROOT_DIR}" -B
    "${LITEKERNEL_XCFRAMEWORK_SIM_BUILD_DIR}" -GXcode -DCMAKE_SYSTEM_NAME=iOS
    -DCMAKE_OSX_SYSROOT=iphonesimulator -DCMAKE_OSX_ARCHITECTURES=arm64
    -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0
    -DCMAKE_Swift_COMPILER_FORCED=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=OFF
    -DCMAKE_SUPPRESS_REGENERATION=ON
    -DLITEKERNEL_WITH_LITERTLM=ON
    -DLITEKERNEL_LITERTLM_PREBUILT=ON
    "-DLITEKERNEL_LITERTLM_IOS_METAL_GPU=${LITEKERNEL_LITERTLM_IOS_METAL_GPU}"
    -DCMAKE_XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH=NO
    -DCMAKE_XCODE_ATTRIBUTE_ENABLE_PARALLEL_BUILD=YES
    -DCMAKE_XCODE_ATTRIBUTE_PARALLELIZE_TARGETS=YES)

add_custom_target(
  configure_xcframework_device
  COMMAND
    ${CMAKE_COMMAND} -S "${LITEKERNEL_XCFRAMEWORK_ROOT_DIR}" -B
    "${LITEKERNEL_XCFRAMEWORK_DEV_BUILD_DIR}" -GXcode -DCMAKE_SYSTEM_NAME=iOS
    -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64
    -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0
    -DCMAKE_Swift_COMPILER_FORCED=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=OFF
    -DCMAKE_SUPPRESS_REGENERATION=ON
    -DLITEKERNEL_WITH_LITERTLM=ON
    -DLITEKERNEL_LITERTLM_PREBUILT=ON
    "-DLITEKERNEL_LITERTLM_IOS_METAL_GPU=${LITEKERNEL_LITERTLM_IOS_METAL_GPU}"
    -DCMAKE_XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH=NO
    -DCMAKE_XCODE_ATTRIBUTE_ENABLE_PARALLEL_BUILD=YES
    -DCMAKE_XCODE_ATTRIBUTE_PARALLELIZE_TARGETS=YES)

add_custom_target(
  build_core_sim
  COMMAND ${CMAKE_COMMAND} --build "${LITEKERNEL_XCFRAMEWORK_SIM_BUILD_DIR}" --config
          Release --parallel --target LiteKernelCore
  DEPENDS configure_xcframework_sim)

add_custom_target(
  build_memory_sim
  COMMAND ${CMAKE_COMMAND} --build "${LITEKERNEL_XCFRAMEWORK_SIM_BUILD_DIR}" --config
          Release --parallel --target LiteKernelMemory
  DEPENDS configure_xcframework_sim build_core_sim)

add_custom_target(
  build_ai_sim
  COMMAND ${CMAKE_COMMAND} --build "${LITEKERNEL_XCFRAMEWORK_SIM_BUILD_DIR}" --config
          Release --parallel --target LiteKernelAI
  DEPENDS configure_xcframework_sim build_memory_sim build_litertlm)

add_custom_target(
  build_core_device
  COMMAND ${CMAKE_COMMAND} --build "${LITEKERNEL_XCFRAMEWORK_DEV_BUILD_DIR}" --config
          Release --parallel --target LiteKernelCore
  DEPENDS configure_xcframework_device)

add_custom_target(
  build_memory_device
  COMMAND ${CMAKE_COMMAND} --build "${LITEKERNEL_XCFRAMEWORK_DEV_BUILD_DIR}" --config
          Release --parallel --target LiteKernelMemory
  DEPENDS configure_xcframework_device build_core_device)

add_custom_target(
  build_ai_device
  COMMAND ${CMAKE_COMMAND} --build "${LITEKERNEL_XCFRAMEWORK_DEV_BUILD_DIR}" --config
          Release --parallel --target LiteKernelAI
  DEPENDS configure_xcframework_device build_memory_device build_litertlm)

add_custom_target(
  package_litekernel_core_xcframework
  COMMAND ${CMAKE_COMMAND} -E make_directory "${LITEKERNEL_XCFRAMEWORK_OUT_DIR}"
  COMMAND ${CMAKE_COMMAND} -E rm -rf
          "${LITEKERNEL_XCFRAMEWORK_OUT_DIR}/LiteKernelCore.xcframework"
  COMMAND
    xcodebuild -create-xcframework -framework
    "${LITEKERNEL_XCFRAMEWORK_SIM_BUILD_DIR}/src/core/Release-iphonesimulator/LiteKernelCore.framework"
    -framework
    "${LITEKERNEL_XCFRAMEWORK_DEV_BUILD_DIR}/src/core/Release-iphoneos/LiteKernelCore.framework"
    -output "${LITEKERNEL_XCFRAMEWORK_OUT_DIR}/LiteKernelCore.xcframework"
  DEPENDS build_core_sim build_core_device)

add_custom_target(
  package_litekernel_memory_xcframework
  COMMAND ${CMAKE_COMMAND} -E make_directory "${LITEKERNEL_XCFRAMEWORK_OUT_DIR}"
  COMMAND ${CMAKE_COMMAND} -E rm -rf
          "${LITEKERNEL_XCFRAMEWORK_OUT_DIR}/LiteKernelMemory.xcframework"
  COMMAND
    xcodebuild -create-xcframework -framework
    "${LITEKERNEL_XCFRAMEWORK_SIM_BUILD_DIR}/src/memory/inmemory/Release-iphonesimulator/LiteKernelMemory.framework"
    -framework
    "${LITEKERNEL_XCFRAMEWORK_DEV_BUILD_DIR}/src/memory/inmemory/Release-iphoneos/LiteKernelMemory.framework"
    -output "${LITEKERNEL_XCFRAMEWORK_OUT_DIR}/LiteKernelMemory.xcframework"
  DEPENDS build_memory_sim build_memory_device)

add_custom_target(
  package_litekernel_ai_litertlm_xcframework
  COMMAND ${CMAKE_COMMAND} -E make_directory "${LITEKERNEL_XCFRAMEWORK_OUT_DIR}"
  COMMAND ${CMAKE_COMMAND} -E rm -rf
          "${LITEKERNEL_XCFRAMEWORK_OUT_DIR}/LiteKernelAI.xcframework"
  COMMAND
    xcodebuild -create-xcframework -framework
    "${LITEKERNEL_XCFRAMEWORK_SIM_BUILD_DIR}/src/ai/litertlm/Release-iphonesimulator/LiteKernelAI.framework"
    -framework
    "${LITEKERNEL_XCFRAMEWORK_DEV_BUILD_DIR}/src/ai/litertlm/Release-iphoneos/LiteKernelAI.framework"
    -output
    "${LITEKERNEL_XCFRAMEWORK_OUT_DIR}/LiteKernelAI.xcframework"
  DEPENDS build_ai_sim build_ai_device)

add_custom_target(
  build_xcframeworks)
add_dependencies(
  build_xcframeworks package_litekernel_core_xcframework
  package_litekernel_memory_xcframework
  package_litekernel_ai_litertlm_xcframework)
