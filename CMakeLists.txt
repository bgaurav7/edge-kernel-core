cmake_minimum_required(VERSION 3.14...3.22)

# ---- Project ----
# Bump everywhere: make set-version VERSION=x.y.z

project(
  CortexKernel
  VERSION 0.0.1
  LANGUAGES CXX)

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

cpmaddpackage(
  NAME
  gluecodium
  GITHUB_REPOSITORY
  heremaps/gluecodium
  GIT_TAG
  14.1.1
  DOWNLOAD_ONLY
  YES)

list(INSERT CMAKE_MODULE_PATH 0 "${gluecodium_SOURCE_DIR}/cmake/modules")
include(gluecodium/Gluecodium)

# ---- Native modules ----
# Root CMakeLists orchestrates modules; each module owns its own target setup
# in its local source/<module>/CMakeLists.txt.

set(_gluecodium_generators cpp)
if(ANDROID)
  list(APPEND _gluecodium_generators android)
endif()
if(CMAKE_GENERATOR STREQUAL "Xcode")
  list(APPEND _gluecodium_generators swift)
endif()

add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/source/greeter")
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/source/kernel")
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/source/connectors/litert")

file(GLOB_RECURSE headers CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h")

target_include_directories(
  Greeter PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
                 $<INSTALL_INTERFACE:include/cortexkernel-${PROJECT_VERSION}>)

if(CMAKE_GENERATOR STREQUAL "Xcode")
  # Mach-O product name (CortexKernel*.framework); CMake target stays Greeter
  # for CortexKernel::Greeter. Plist is generated so bundle id / version match
  # project() (single source of truth with XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER).
  # Match Android library namespaces (platform/android/*/build.gradle.kts).
  set(CORTEX_KERNEL_GREETER_BUNDLE_ID "com.cortexswarm.cortexkernel.greeter")
  set(CORTEX_KERNEL_PROJECT_VERSION "${PROJECT_VERSION}")
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CortexKernelGreeterFrameworkInfo.plist.in"
    "${CMAKE_BINARY_DIR}/CortexKernelGreeterFrameworkInfo.plist" @ONLY)
  set_target_properties(
    Greeter PROPERTIES OUTPUT_NAME CortexKernelGreeter FRAMEWORK TRUE
                       XCODE_ATTRIBUTE_DEFINES_MODULE YES
                       XCODE_ATTRIBUTE_BUILD_LIBRARY_FOR_DISTRIBUTION YES
                       XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER
                       "${CORTEX_KERNEL_GREETER_BUNDLE_ID}"
                       MACOSX_FRAMEWORK_INFO_PLIST
                       "${CMAKE_BINARY_DIR}/CortexKernelGreeterFrameworkInfo.plist")

  set(CORTEX_KERNEL_GREETER_BUNDLE_ID "com.cortexswarm.cortexkernel")
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CortexKernelGreeterFrameworkInfo.plist.in"
    "${CMAKE_BINARY_DIR}/CortexKernelFrameworkInfo.plist" @ONLY)
  set_target_properties(
    CortexKernel PROPERTIES OUTPUT_NAME CortexKernel FRAMEWORK TRUE
                           XCODE_ATTRIBUTE_DEFINES_MODULE YES
                           XCODE_ATTRIBUTE_BUILD_LIBRARY_FOR_DISTRIBUTION YES
                           XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER
                           "${CORTEX_KERNEL_GREETER_BUNDLE_ID}"
                           MACOSX_FRAMEWORK_INFO_PLIST
                           "${CMAKE_BINARY_DIR}/CortexKernelFrameworkInfo.plist")

  set(CORTEX_KERNEL_GREETER_BUNDLE_ID
      "com.cortexswarm.cortexkernel.connectors.litert")
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CortexKernelGreeterFrameworkInfo.plist.in"
    "${CMAKE_BINARY_DIR}/CortexKernelConnectorsLiteRTFrameworkInfo.plist" @ONLY)
  set_target_properties(
    CortexKernelConnectorsLiteRT
    PROPERTIES OUTPUT_NAME CortexKernelConnectorsLiteRT FRAMEWORK TRUE
               XCODE_ATTRIBUTE_DEFINES_MODULE YES
               XCODE_ATTRIBUTE_BUILD_LIBRARY_FOR_DISTRIBUTION YES
               XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER
               "${CORTEX_KERNEL_GREETER_BUNDLE_ID}" MACOSX_FRAMEWORK_INFO_PLIST
               "${CMAKE_BINARY_DIR}/CortexKernelConnectorsLiteRTFrameworkInfo.plist")
endif()

# ---- Create an installable target ----
# this allows users to install and find the library via `find_package(Greeter)`
# → imported target CortexKernel::Greeter.

# PackageProject NAME must match add_library target; NAMESPACE is the CMake
# package prefix for exports. TheLartians/PackageProject.cmake has no FRAMEWORK
# DESTINATION; Greeter is a Mach-O framework when using the Xcode generator
# (Swift / iOS), so skip install rules for that configuration.
if(NOT CMAKE_GENERATOR STREQUAL "Xcode")
  packageproject(
    NAME
    Greeter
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
    "fmt 10.2.1")
endif()
