cmake_minimum_required(VERSION 3.14...3.22)

# ---- Project ----
# Bump everywhere: make set-version VERSION=x.y.z

project(
  CortexKernel
  VERSION 0.0.1
  LANGUAGES CXX)

# Main line: CMake project name and primary library target are both CortexKernel
# (source/kernel/, full Gluecodium COMMON + Kernel Lime). CortexKernelGreeter
# and CortexKernelConnectorsLiteRT are MAIN_ONLY and link CortexKernel.
# Non-Xcode: three PackageProject installs in that dependency order
# (find_package / CortexKernel::* imported targets).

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

# Single source of truth (also GLUECODIUM_VERSION on native targets).
set(CORTEX_KERNEL_GLUECODIUM_VERSION "14.1.1")
set(CORTEX_KERNEL_CXX_STANDARD 17)

cpmaddpackage(
  NAME
  gluecodium
  GITHUB_REPOSITORY
  heremaps/gluecodium
  GIT_TAG
  ${CORTEX_KERNEL_GLUECODIUM_VERSION}
  DOWNLOAD_ONLY
  YES)

list(INSERT CMAKE_MODULE_PATH 0 "${gluecodium_SOURCE_DIR}/cmake/modules")
include(gluecodium/Gluecodium)
if(CMAKE_GENERATOR STREQUAL "Xcode")
  include(gluecodium/Swift)
endif()

# ---- Native modules ----
# Root CMakeLists orchestrates modules; each module owns its own target setup in
# its local source/<module>/CMakeLists.txt.

set(_gluecodium_generators cpp)
if(ANDROID)
  list(APPEND _gluecodium_generators android-kotlin)
endif()
if(CMAKE_GENERATOR STREQUAL "Xcode")
  list(APPEND _gluecodium_generators swift)
endif()

# Kernel first: full Gluecodium generation; CortexKernelGreeter and LiteRT use
# MAIN_ONLY and link CortexKernel (Android DEX).
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/source/kernel")
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/source/greeter")
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/source/connectors/litert")

target_include_directories(
  CortexKernel
  PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
         $<INSTALL_INTERFACE:include/cortexkernel-${PROJECT_VERSION}>)

target_include_directories(
  CortexKernelGreeter
  PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
         $<INSTALL_INTERFACE:include/cortexkernel-${PROJECT_VERSION}>)

target_include_directories(
  CortexKernelConnectorsLiteRT
  PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
         $<INSTALL_INTERFACE:include/cortexkernel-${PROJECT_VERSION}>)

if(CMAKE_GENERATOR STREQUAL "Xcode")
  # Framework order: CortexKernel → CortexKernelGreeter →
  # CortexKernelConnectorsLiteRT. Plist + bundle ids align with platform/android
  # namespaces.
  set(CORTEX_KERNEL_PROJECT_VERSION "${PROJECT_VERSION}")

  set(_CK_BUNDLE_KERNEL "com.cortexswarm.cortexkernel")
  set(CORTEX_KERNEL_FRAMEWORK_BUNDLE_ID "${_CK_BUNDLE_KERNEL}")
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CortexKernelFrameworkInfo.plist.in"
    "${CMAKE_BINARY_DIR}/CortexKernelFrameworkInfo.plist" @ONLY)
  # Swift module `CortexKernel` (Package.swift); Gluecodium
  # `-import-underlying-module`.
  set_target_properties(
    CortexKernel
    PROPERTIES OUTPUT_NAME CortexKernel
               FRAMEWORK TRUE
               XCODE_ATTRIBUTE_DEFINES_MODULE YES
               XCODE_ATTRIBUTE_BUILD_LIBRARY_FOR_DISTRIBUTION YES
               XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${_CK_BUNDLE_KERNEL}"
               MACOSX_FRAMEWORK_INFO_PLIST
               "${CMAKE_BINARY_DIR}/CortexKernelFrameworkInfo.plist")

  set(_CK_BUNDLE_GREETER "com.cortexswarm.cortexkernel.greeter")
  set(CORTEX_KERNEL_FRAMEWORK_BUNDLE_ID "${_CK_BUNDLE_GREETER}")
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CortexKernelFrameworkInfo.plist.in"
    "${CMAKE_BINARY_DIR}/CortexKernelGreeterFrameworkInfo.plist" @ONLY)
  set_target_properties(
    CortexKernelGreeter
    PROPERTIES OUTPUT_NAME CortexKernelGreeter
               FRAMEWORK TRUE
               XCODE_ATTRIBUTE_DEFINES_MODULE YES
               XCODE_ATTRIBUTE_BUILD_LIBRARY_FOR_DISTRIBUTION YES
               XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${_CK_BUNDLE_GREETER}"
               MACOSX_FRAMEWORK_INFO_PLIST
               "${CMAKE_BINARY_DIR}/CortexKernelGreeterFrameworkInfo.plist")

  set(_CK_BUNDLE_LITERT "com.cortexswarm.cortexkernel.connectors.litert")
  set(CORTEX_KERNEL_FRAMEWORK_BUNDLE_ID "${_CK_BUNDLE_LITERT}")
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CortexKernelFrameworkInfo.plist.in"
    "${CMAKE_BINARY_DIR}/CortexKernelConnectorsLiteRTFrameworkInfo.plist" @ONLY)
  set_target_properties(
    CortexKernelConnectorsLiteRT
    PROPERTIES
      OUTPUT_NAME CortexKernelConnectorsLiteRT
      FRAMEWORK TRUE
      XCODE_ATTRIBUTE_DEFINES_MODULE YES
      XCODE_ATTRIBUTE_BUILD_LIBRARY_FOR_DISTRIBUTION YES
      XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${_CK_BUNDLE_LITERT}"
      MACOSX_FRAMEWORK_INFO_PLIST
      "${CMAKE_BINARY_DIR}/CortexKernelConnectorsLiteRTFrameworkInfo.plist")
endif()

# ---- Install / find_package (non-framework builds only) ----
# Order: CortexKernel → CortexKernelGreeter → CortexKernelConnectorsLiteRT. Each
# produces <Name>Config.cmake and CortexKernel::<Name> imported targets;
# satellites declare a dependency on the CortexKernel package. Mach-O frameworks
# use the Xcode branch above instead.
if(NOT CMAKE_GENERATOR STREQUAL "Xcode")
  include(GNUInstallDirs)

  packageproject(
    NAME
    CortexKernel
    VERSION
    ${PROJECT_VERSION}
    NAMESPACE
    CortexKernel
    BINARY_DIR
    ${PROJECT_BINARY_DIR}
    INCLUDE_DIR
    ${PROJECT_SOURCE_DIR}/include
    INCLUDE_DESTINATION
    include/cortexkernel-${PROJECT_VERSION}
    COMPATIBILITY
    SameMajorVersion)

  packageproject(
    NAME
    CortexKernelGreeter
    VERSION
    ${PROJECT_VERSION}
    NAMESPACE
    CortexKernel
    BINARY_DIR
    ${PROJECT_BINARY_DIR}
    INCLUDE_DIR
    ${PROJECT_SOURCE_DIR}/include
    INCLUDE_DESTINATION
    include/cortexkernel-${PROJECT_VERSION}
    VERSION_HEADER
    "greeter/version.h"
    COMPATIBILITY
    SameMajorVersion
    DEPENDENCIES
    "fmt 10.2.1"
    "CortexKernel ${PROJECT_VERSION}")

  packageproject(
    NAME
    CortexKernelConnectorsLiteRT
    VERSION
    ${PROJECT_VERSION}
    NAMESPACE
    CortexKernel
    BINARY_DIR
    ${PROJECT_BINARY_DIR}
    INCLUDE_DIR
    ${PROJECT_SOURCE_DIR}/include
    INCLUDE_DESTINATION
    include/cortexkernel-${PROJECT_VERSION}
    COMPATIBILITY
    SameMajorVersion
    DEPENDENCIES
    "CortexKernel ${PROJECT_VERSION}")
endif()

# Unit tests (doctest): primary target CortexKernel; Greeter and LiteRT included
# in the same test binary. Configure with `cmake -S test -B build/test` or add
# `test/` via `all/CMakeLists.txt`.
