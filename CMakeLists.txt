cmake_minimum_required(VERSION 3.14...3.22)

# ---- Project ----
# Bump everywhere: make set-version VERSION=x.y.z

project(
  CortexKernel
  VERSION 1.0.0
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

# ---- Gluecodium + native library targets (Greeter; add more by repeating this
# block) ----
# Put C++ implementations under source/<package>/ (e.g.
# source/greeter/GreeterImpl.cpp). Each iOS framework target must be listed in
# scripts/build-ios-xcframeworks.sh and platform/ios/Package.swift. Exported as
# CortexKernel::Greeter (see packageProject NAMESPACE below). project() stays
# CortexKernel.

set(_gluecodium_generators cpp)
if(ANDROID)
  list(APPEND _gluecodium_generators android)
endif()
if(CMAKE_GENERATOR STREQUAL "Xcode")
  list(APPEND _gluecodium_generators swift)
endif()

if(ANDROID)
  add_library(Greeter SHARED
              "${CMAKE_CURRENT_SOURCE_DIR}/source/greeter/GreeterImpl.cpp")
  # Keep JNI name libcortexkernel.so / System.loadLibrary("CortexKernel")
  set_target_properties(Greeter PROPERTIES OUTPUT_NAME CortexKernel)
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
  # Shared library + Swift generator produce a framework (Gluecodium calculator
  # pattern).
  add_library(Greeter SHARED
              "${CMAKE_CURRENT_SOURCE_DIR}/source/greeter/GreeterImpl.cpp")
else()
  add_library(Greeter STATIC
              "${CMAKE_CURRENT_SOURCE_DIR}/source/greeter/GreeterImpl.cpp")
endif()

# Match the CPM tag; Gradle resolves `com.here.gluecodium:gluecodium` from
# mavenLocal after running `./gradlew publishToMavenLocal` in
# `${gluecodium_SOURCE_DIR}` (documented in README).
set_target_properties(Greeter PROPERTIES GLUECODIUM_VERSION "14.1.1")

gluecodium_generate(Greeter GENERATORS ${_gluecodium_generators})

gluecodium_target_lime_sources(Greeter PUBLIC
                               "${CMAKE_CURRENT_SOURCE_DIR}/lime/Greeter.lime")

set_target_properties(Greeter PROPERTIES CXX_STANDARD 17)

if(ANDROID)
  set_target_properties(
    Greeter
    PROPERTIES GLUECODIUM_JAVA_NONNULL_ANNOTATION "androidx.annotation.NonNull"
               GLUECODIUM_JAVA_NULLABLE_ANNOTATION
               "androidx.annotation.Nullable"
               GLUECODIUM_JAVA_PACKAGE "com.cortexswarm")
endif()

# being a cross-platform target, we enforce standards conformance on MSVC
target_compile_options(Greeter
                       PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")

# Link dependencies
target_link_libraries(Greeter PRIVATE fmt::fmt)

# Android 15+ / 16 KB page-size devices (Play requirement): align ELF LOAD segments.
# See https://developer.android.com/guide/practices/page-sizes
if(ANDROID)
  target_link_options(Greeter PRIVATE "LINKER:-z,max-page-size=16384")
endif()

# ---- Stub targets: CortexKernel runtime + LiteRT connector ----
# Android: SHARED JNI for platform/android/CortexKernel and
# CortexKernelConnectorsLiteRT (same root CMakeLists.txt path as Greeter; AGP
# builds one target per module via cmake.targets). OUTPUT_NAME avoids clashing
# with Greeter's libcortexkernel.so (Greeter target OUTPUT_NAME CortexKernel).
# Host: STATIC libraries for desktop/test CMake builds.
#
# Future: gluecodium_generate(CortexKernel …) and Lime under lime/kernel/
# Future: LiteRT — find_package / FetchContent / AAR — not linked yet.

if(ANDROID)
  add_library(CortexKernel SHARED
              "${CMAKE_CURRENT_SOURCE_DIR}/source/kernel/CortexKernelImpl.cpp")
  set_target_properties(CortexKernel PROPERTIES OUTPUT_NAME CortexKernelNative
                                                CXX_STANDARD 17)
  target_compile_options(
    CortexKernel
    PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
  target_link_options(CortexKernel PRIVATE "LINKER:-z,max-page-size=16384")

  add_library(CortexKernelConnectorsLiteRT SHARED
              "${CMAKE_CURRENT_SOURCE_DIR}/source/connectors/litert/LiteRTConnector.cpp")
  set_target_properties(CortexKernelConnectorsLiteRT PROPERTIES CXX_STANDARD 17)
  target_compile_options(
    CortexKernelConnectorsLiteRT
    PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
  target_link_libraries(CortexKernelConnectorsLiteRT PRIVATE CortexKernel)
  target_link_options(CortexKernelConnectorsLiteRT PRIVATE
                      "LINKER:-z,max-page-size=16384")
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
  add_library(CortexKernel SHARED
              "${CMAKE_CURRENT_SOURCE_DIR}/source/kernel/CortexKernelImpl.cpp")
  add_library(CortexKernelConnectorsLiteRT SHARED
              "${CMAKE_CURRENT_SOURCE_DIR}/source/connectors/litert/LiteRTConnector.cpp")
  set_target_properties(
    CortexKernel CortexKernelConnectorsLiteRT
    PROPERTIES CXX_STANDARD 17)
  target_link_libraries(CortexKernelConnectorsLiteRT PRIVATE CortexKernel)
  target_compile_options(
    CortexKernel
    PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
  target_compile_options(
    CortexKernelConnectorsLiteRT
    PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
else()
  add_library(CortexKernel STATIC
              "${CMAKE_CURRENT_SOURCE_DIR}/source/kernel/CortexKernelImpl.cpp")
  add_library(CortexKernelConnectorsLiteRT STATIC
              "${CMAKE_CURRENT_SOURCE_DIR}/source/connectors/litert/LiteRTConnector.cpp")
  set_target_properties(
    CortexKernel CortexKernelConnectorsLiteRT
    PROPERTIES CXX_STANDARD 17)
  target_link_libraries(CortexKernelConnectorsLiteRT PRIVATE CortexKernel)
  target_compile_options(
    CortexKernel
    PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
  target_compile_options(
    CortexKernelConnectorsLiteRT
    PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
endif()

file(GLOB_RECURSE headers CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h")

target_include_directories(
  Greeter PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
                 $<INSTALL_INTERFACE:include/cortexkernel-${PROJECT_VERSION}>)

if(CMAKE_GENERATOR STREQUAL "Xcode")
  # Mach-O product name (CortexKernel*.framework); CMake target stays Greeter
  # for CortexKernel::Greeter. Plist is generated so bundle id / version match
  # project() (single source of truth with XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER).
  set(CORTEX_KERNEL_GREETER_BUNDLE_ID "com.cortexswarm.cortexkernel.CortexKernelGreeter")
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

  set(CORTEX_KERNEL_GREETER_BUNDLE_ID "com.cortexswarm.cortexkernel.CortexKernel")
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
      "com.cortexswarm.cortexkernel.CortexKernelConnectorsLiteRT")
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
