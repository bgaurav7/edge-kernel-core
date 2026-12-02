cmake_minimum_required(VERSION 3.14...3.22)

# ---- Project ----
# Bump everywhere: make set-version VERSION=x.y.z

project(
  LiteKernel
  VERSION 0.0.1
  LANGUAGES CXX)

# Main line: CMake project name is LiteKernel; primary library target is
# LiteKernelCore (core/, full Gluecodium COMMON).
# LiteKernelMemory and LiteKernelAI are MAIN_ONLY and link
# LiteKernelCore. Non-Xcode: three PackageProject installs in that dependency
# order (find_package / LiteKernel::* imported targets).

# macOS-only LiteRT-LM GPU path (Metal-backed through LiteRT-LM/Bazel). Keep OFF
# by default to preserve CPU-first behavior across all platforms.
option(LITEKERNEL_LITERTLM_MACOS_METAL_GPU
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
if(LITEKERNEL_LITERTLM_MACOS_METAL_GPU AND CMAKE_SYSTEM_NAME STREQUAL "Darwin")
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
set(LITEKERNEL_GLUECODIUM_VERSION "14.1.1")
set(LITEKERNEL_CXX_STANDARD 20)

cpmaddpackage(
  NAME
  gluecodium
  GITHUB_REPOSITORY
  heremaps/gluecodium
  GIT_TAG
  ${LITEKERNEL_GLUECODIUM_VERSION}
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

# Kernel first: full Gluecodium generation; LiteKernelMemory and LiteRT use
# MAIN_ONLY and link LiteKernelCore (Android DEX).
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/src/core")
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/src/memory/inmemory")
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/src/ai/runtime")
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/src/ai/litertlm")

target_include_directories(
  LiteKernelCore
  PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
         $<INSTALL_INTERFACE:include/litekernel-${PROJECT_VERSION}>)

target_include_directories(
  LiteKernelMemory
  PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
         $<INSTALL_INTERFACE:include/litekernel-${PROJECT_VERSION}>)

target_include_directories(
  LiteKernelAI
  PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
         $<INSTALL_INTERFACE:include/litekernel-${PROJECT_VERSION}>)

if(CMAKE_GENERATOR STREQUAL "Xcode")
  # Framework order: LiteKernelCore → LiteKernelMemory →
  # LiteKernelAI. Plist + bundle ids align with platforms/android
  # namespaces.
  set(LITEKERNEL_PROJECT_VERSION "${PROJECT_VERSION}")

  set(_LITEKERNEL_BUNDLE_KERNEL "io.github.bgaurav7.litekernel.core")
  set(LITEKERNEL_FRAMEWORK_BUNDLE_ID "${_LITEKERNEL_BUNDLE_KERNEL}")
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/LiteKernelFrameworkInfo.plist.in"
    "${CMAKE_BINARY_DIR}/LiteKernelFrameworkInfo.plist" @ONLY)
  # Swift module `LiteKernelCore` (Package.swift); Gluecodium
  # `-import-underlying-module`. MAIN_ONLY frameworks (Memory, AiLiteRtLm) need
  # Core's conversion glue public.
  set_target_properties(
    LiteKernelCore
    PROPERTIES OUTPUT_NAME LiteKernelCore
               FRAMEWORK TRUE
               GLUECODIUM_SWIFT_EXPOSE_INTERNALS ON
               XCODE_ATTRIBUTE_DEFINES_MODULE YES
               XCODE_ATTRIBUTE_BUILD_LIBRARY_FOR_DISTRIBUTION YES
               XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${_LITEKERNEL_BUNDLE_KERNEL}"
               MACOSX_FRAMEWORK_INFO_PLIST
               "${CMAKE_BINARY_DIR}/LiteKernelFrameworkInfo.plist")

  set(_LITEKERNEL_BUNDLE_MEMORY "io.github.bgaurav7.litekernel.memory.inmemory")
  set(LITEKERNEL_FRAMEWORK_BUNDLE_ID "${_LITEKERNEL_BUNDLE_MEMORY}")
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/LiteKernelFrameworkInfo.plist.in"
    "${CMAKE_BINARY_DIR}/LiteKernelMemoryFrameworkInfo.plist" @ONLY)
  set_target_properties(
    LiteKernelMemory
    PROPERTIES OUTPUT_NAME LiteKernelMemory
               FRAMEWORK TRUE
               XCODE_ATTRIBUTE_DEFINES_MODULE YES
               XCODE_ATTRIBUTE_BUILD_LIBRARY_FOR_DISTRIBUTION YES
               XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${_LITEKERNEL_BUNDLE_MEMORY}"
               MACOSX_FRAMEWORK_INFO_PLIST
               "${CMAKE_BINARY_DIR}/LiteKernelMemoryFrameworkInfo.plist")

  set(_LITEKERNEL_BUNDLE_LITERTLM "io.github.bgaurav7.litekernel.ai.litertlm")
  set(LITEKERNEL_FRAMEWORK_BUNDLE_ID "${_LITEKERNEL_BUNDLE_LITERTLM}")
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/LiteKernelFrameworkInfo.plist.in"
    "${CMAKE_BINARY_DIR}/LiteKernelAIFrameworkInfo.plist" @ONLY)
  set_target_properties(
    LiteKernelAI
    PROPERTIES OUTPUT_NAME LiteKernelAI
               FRAMEWORK TRUE
               XCODE_ATTRIBUTE_DEFINES_MODULE YES
               XCODE_ATTRIBUTE_BUILD_LIBRARY_FOR_DISTRIBUTION YES
               XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER
               "${_LITEKERNEL_BUNDLE_LITERTLM}"
               MACOSX_FRAMEWORK_INFO_PLIST
               "${CMAKE_BINARY_DIR}/LiteKernelAIFrameworkInfo.plist")
endif()

# ---- Install / find_package (non-framework builds only) ----
# Order: LiteKernelCore → LiteKernelMemory → LiteKernelAI. Each
# produces <Name>Config.cmake and LiteKernel::<Name> imported targets;
# satellites declare a dependency on the LiteKernelCore package. Mach-O
# frameworks use the Xcode branch above instead.
if(NOT CMAKE_GENERATOR STREQUAL "Xcode")
  include(GNUInstallDirs)

  packageproject(
    NAME
    LiteKernelCore
    VERSION
    ${PROJECT_VERSION}
    NAMESPACE
    LiteKernel
    BINARY_DIR
    ${PROJECT_BINARY_DIR}
    INCLUDE_DIR
    ${PROJECT_SOURCE_DIR}/include
    INCLUDE_DESTINATION
    include/litekernel-${PROJECT_VERSION}
    COMPATIBILITY
    SameMajorVersion)

  packageproject(
    NAME
    LiteKernelMemory
    VERSION
    ${PROJECT_VERSION}
    NAMESPACE
    LiteKernel
    BINARY_DIR
    ${PROJECT_BINARY_DIR}
    INCLUDE_DIR
    ${PROJECT_SOURCE_DIR}/include
    INCLUDE_DESTINATION
    include/litekernel-${PROJECT_VERSION}
    VERSION_HEADER
    "memory/version.h"
    COMPATIBILITY
    SameMajorVersion
    DEPENDENCIES
    "fmt 10.2.1"
    "LiteKernelCore ${PROJECT_VERSION}")



  packageproject(
    NAME
    LiteKernelAiRuntime
    VERSION
    ${PROJECT_VERSION}
    NAMESPACE
    LiteKernel
    BINARY_DIR
    ${PROJECT_BINARY_DIR}
    INCLUDE_DIR
    ${PROJECT_SOURCE_DIR}/src/ai/runtime
    INCLUDE_DESTINATION
    include/litekernel-${PROJECT_VERSION}
    COMPATIBILITY
    SameMajorVersion
    DEPENDENCIES
    "LiteKernelCore ${PROJECT_VERSION}")

  packageproject(
    NAME
    LiteKernelAI
    VERSION
    ${PROJECT_VERSION}
    NAMESPACE
    LiteKernel
    BINARY_DIR
    ${PROJECT_BINARY_DIR}
    INCLUDE_DIR
    ${PROJECT_SOURCE_DIR}/include
    INCLUDE_DESTINATION
    include/litekernel-${PROJECT_VERSION}
    COMPATIBILITY
    SameMajorVersion
    DEPENDENCIES
    "LiteKernelCore ${PROJECT_VERSION}"
    "LiteKernelAiRuntime ${PROJECT_VERSION}")
endif()

# Unit tests (doctest): primary target LiteKernelCore; Memory and LiteRT
# included in the same test binary. Configure with `cmake -S test -B
# build/test`.
