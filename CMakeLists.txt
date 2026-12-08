cmake_minimum_required(VERSION 3.14...3.22)

# ---- Project ----
# Bump everywhere: make set-version VERSION=x.y.z

project(
  EdgeKernel
  VERSION 0.1.0
  LANGUAGES CXX)

# Main line: CMake project name is EdgeKernel; primary library target is
# EdgeKernelCore (core/, full Gluecodium COMMON).
# EdgeKernelMemory and EdgeKernelAI are MAIN_ONLY and link
# EdgeKernelCore. Non-Xcode: three PackageProject installs in that dependency
# order (find_package / EdgeKernel::* imported targets).

# macOS-only LiteRT-LM GPU path (Metal-backed through LiteRT-LM/Bazel). Keep OFF
# by default to preserve CPU-first behavior across all platforms.
option(EDGEKERNEL_LITERTLM_MACOS_METAL_GPU
       "Enable macOS LiteRT-LM GPU acceleration via Metal delegate" OFF)

# ---- Include guards ----

if(PROJECT_SOURCE_DIR STREQUAL PROJECT_BINARY_DIR)
  message(
    FATAL_ERROR
      "In-source builds not allowed. Please make a new directory (called a build directory) and run CMake from there."
  )
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode")
  enable_language(Swift)
endif()

# Only enable Objective-C/Objective-C++ when explicitly opting into macOS
# LiteRT-LM GPU support. This avoids expanding language/toolchain surfaces on
# non-macOS and CPU-only builds.
if(EDGEKERNEL_LITERTLM_MACOS_METAL_GPU AND CMAKE_SYSTEM_NAME STREQUAL "Darwin")
  enable_language(OBJC OBJCXX)
endif()

# ---- Add dependencies via CPM ----
# see https://github.com/TheLartians/CPM.cmake for more info

include(cmake/CPM.cmake)

# PackageProject.cmake will be used to make our target installable
cpmaddpackage("gh:TheLartians/PackageProject.cmake@1.8.0")

cpmaddpackage(
  NAME
  fmt
  GIT_TAG
  10.2.1
  GITHUB_REPOSITORY
  fmtlib/fmt
  OPTIONS
  "FMT_INSTALL YES" # create an installable target
)

cpmaddpackage("gh:nlohmann/json@3.11.3")

# Single source of truth (also GLUECODIUM_VERSION on native targets).
set(EDGEKERNEL_GLUECODIUM_VERSION "14.1.1")
set(EDGEKERNEL_CXX_STANDARD 20)

cpmaddpackage(
  NAME
  gluecodium
  GITHUB_REPOSITORY
  heremaps/gluecodium
  GIT_TAG
  ${EDGEKERNEL_GLUECODIUM_VERSION}
  DOWNLOAD_ONLY
  YES)

list(INSERT CMAKE_MODULE_PATH 0 "${gluecodium_SOURCE_DIR}/cmake/modules")
include(gluecodium/Gluecodium)
if(CMAKE_GENERATOR STREQUAL "Xcode")
  include(gluecodium/Swift)
endif()

# ---- Native modules ----
# Root CMakeLists orchestrates modules; core/CMakeLists owns the kernel module.

set(_gluecodium_generators cpp)
if(ANDROID)
  list(APPEND _gluecodium_generators android-kotlin)
endif()
if(CMAKE_GENERATOR STREQUAL "Xcode")
  list(APPEND _gluecodium_generators swift)
endif()

# Kernel first: full Gluecodium generation; EdgeKernelMemory and LiteRT use
# MAIN_ONLY and link EdgeKernelCore (Android DEX).
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/src/core")
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/src/memory/inmemory")
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/src/ai/runtime")
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/src/ai/litertlm")

target_include_directories(
  EdgeKernelCore
  PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
         $<INSTALL_INTERFACE:include/edgekernel-${PROJECT_VERSION}>)

target_include_directories(
  EdgeKernelMemory
  PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
         $<INSTALL_INTERFACE:include/edgekernel-${PROJECT_VERSION}>)

target_include_directories(
  EdgeKernelAI
  PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
         $<INSTALL_INTERFACE:include/edgekernel-${PROJECT_VERSION}>)

if(CMAKE_GENERATOR STREQUAL "Xcode")
  # Framework order: EdgeKernelCore → EdgeKernelMemory →
  # EdgeKernelAI. Plist + bundle ids align with platforms/android
  # namespaces.
  set(EDGEKERNEL_PROJECT_VERSION "${PROJECT_VERSION}")

  set(_EDGEKERNEL_BUNDLE_KERNEL "io.github.bgaurav7.edgekernel.core")
  set(EDGEKERNEL_FRAMEWORK_BUNDLE_ID "${_EDGEKERNEL_BUNDLE_KERNEL}")
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EdgeKernelFrameworkInfo.plist.in"
    "${CMAKE_BINARY_DIR}/EdgeKernelFrameworkInfo.plist" @ONLY)
  # Swift module `EdgeKernelCore` (Package.swift); Gluecodium
  # `-import-underlying-module`. MAIN_ONLY frameworks (Memory, AiLiteRtLm) need
  # Core's conversion glue public.
  set_target_properties(
    EdgeKernelCore
    PROPERTIES OUTPUT_NAME EdgeKernelCore
               FRAMEWORK TRUE
               GLUECODIUM_SWIFT_EXPOSE_INTERNALS ON
               XCODE_ATTRIBUTE_DEFINES_MODULE YES
               XCODE_ATTRIBUTE_BUILD_LIBRARY_FOR_DISTRIBUTION YES
               XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${_EDGEKERNEL_BUNDLE_KERNEL}"
               MACOSX_FRAMEWORK_INFO_PLIST
               "${CMAKE_BINARY_DIR}/EdgeKernelFrameworkInfo.plist")

  set(_EDGEKERNEL_BUNDLE_MEMORY "io.github.bgaurav7.edgekernel.memory.inmemory")
  set(EDGEKERNEL_FRAMEWORK_BUNDLE_ID "${_EDGEKERNEL_BUNDLE_MEMORY}")
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EdgeKernelFrameworkInfo.plist.in"
    "${CMAKE_BINARY_DIR}/EdgeKernelMemoryFrameworkInfo.plist" @ONLY)
  set_target_properties(
    EdgeKernelMemory
    PROPERTIES OUTPUT_NAME EdgeKernelMemory
               FRAMEWORK TRUE
               XCODE_ATTRIBUTE_DEFINES_MODULE YES
               XCODE_ATTRIBUTE_BUILD_LIBRARY_FOR_DISTRIBUTION YES
               XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${_EDGEKERNEL_BUNDLE_MEMORY}"
               MACOSX_FRAMEWORK_INFO_PLIST
               "${CMAKE_BINARY_DIR}/EdgeKernelMemoryFrameworkInfo.plist")

  set(_EDGEKERNEL_BUNDLE_LITERTLM "io.github.bgaurav7.edgekernel.ai.litertlm")
  set(EDGEKERNEL_FRAMEWORK_BUNDLE_ID "${_EDGEKERNEL_BUNDLE_LITERTLM}")
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EdgeKernelFrameworkInfo.plist.in"
    "${CMAKE_BINARY_DIR}/EdgeKernelAIFrameworkInfo.plist" @ONLY)
  set_target_properties(
    EdgeKernelAI
    PROPERTIES OUTPUT_NAME EdgeKernelAI
               FRAMEWORK TRUE
               XCODE_ATTRIBUTE_DEFINES_MODULE YES
               XCODE_ATTRIBUTE_BUILD_LIBRARY_FOR_DISTRIBUTION YES
               XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER
               "${_EDGEKERNEL_BUNDLE_LITERTLM}"
               MACOSX_FRAMEWORK_INFO_PLIST
               "${CMAKE_BINARY_DIR}/EdgeKernelAIFrameworkInfo.plist")
endif()

# ---- Install / find_package (non-framework builds only) ----
# Order: EdgeKernelCore → EdgeKernelMemory → EdgeKernelAI. Each
# produces <Name>Config.cmake and EdgeKernel::<Name> imported targets;
# satellites declare a dependency on the EdgeKernelCore package. Mach-O
# frameworks use the Xcode branch above instead.
if(NOT CMAKE_GENERATOR STREQUAL "Xcode")
  include(GNUInstallDirs)

  packageproject(
    NAME
    EdgeKernelCore
    VERSION
    ${PROJECT_VERSION}
    NAMESPACE
    EdgeKernel
    BINARY_DIR
    ${PROJECT_BINARY_DIR}
    INCLUDE_DIR
    ${PROJECT_SOURCE_DIR}/include
    INCLUDE_DESTINATION
    include/edgekernel-${PROJECT_VERSION}
    COMPATIBILITY
    SameMajorVersion)

  packageproject(
    NAME
    EdgeKernelMemory
    VERSION
    ${PROJECT_VERSION}
    NAMESPACE
    EdgeKernel
    BINARY_DIR
    ${PROJECT_BINARY_DIR}
    INCLUDE_DIR
    ${PROJECT_SOURCE_DIR}/include
    INCLUDE_DESTINATION
    include/edgekernel-${PROJECT_VERSION}
    VERSION_HEADER
    "memory/version.h"
    COMPATIBILITY
    SameMajorVersion
    DEPENDENCIES
    "fmt 10.2.1"
    "EdgeKernelCore ${PROJECT_VERSION}")



  packageproject(
    NAME
    EdgeKernelAiRuntime
    VERSION
    ${PROJECT_VERSION}
    NAMESPACE
    EdgeKernel
    BINARY_DIR
    ${PROJECT_BINARY_DIR}
    INCLUDE_DIR
    ${PROJECT_SOURCE_DIR}/src/ai/runtime
    INCLUDE_DESTINATION
    include/edgekernel-${PROJECT_VERSION}
    COMPATIBILITY
    SameMajorVersion
    DEPENDENCIES
    "EdgeKernelCore ${PROJECT_VERSION}")

  packageproject(
    NAME
    EdgeKernelAI
    VERSION
    ${PROJECT_VERSION}
    NAMESPACE
    EdgeKernel
    BINARY_DIR
    ${PROJECT_BINARY_DIR}
    INCLUDE_DIR
    ${PROJECT_SOURCE_DIR}/include
    INCLUDE_DESTINATION
    include/edgekernel-${PROJECT_VERSION}
    COMPATIBILITY
    SameMajorVersion
    DEPENDENCIES
    "EdgeKernelCore ${PROJECT_VERSION}"
    "EdgeKernelAiRuntime ${PROJECT_VERSION}")
endif()

# Unit tests (doctest): primary target EdgeKernelCore; Memory and LiteRT
# included in the same test binary. Configure with `cmake -S test -B
# build/test`.
