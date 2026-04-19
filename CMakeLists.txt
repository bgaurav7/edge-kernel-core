cmake_minimum_required(VERSION 3.14...3.22)

# ---- Project ----

project(
  CortexKernel
  VERSION 1.0
  LANGUAGES CXX
)

# ---- Include guards ----

if(PROJECT_SOURCE_DIR STREQUAL PROJECT_BINARY_DIR)
  message(
    FATAL_ERROR
      "In-source builds not allowed. Please make a new directory (called a build directory) and run CMake from there."
  )
endif()

# ---- Add dependencies via CPM ----
# see https://github.com/TheLartians/CPM.cmake for more info

include(cmake/CPM.cmake)

# PackageProject.cmake will be used to make our target installable
CPMAddPackage("gh:TheLartians/PackageProject.cmake@1.8.0")

CPMAddPackage(
  NAME fmt
  GIT_TAG 10.2.1
  GITHUB_REPOSITORY fmtlib/fmt
  OPTIONS "FMT_INSTALL YES" # create an installable target
)

CPMAddPackage(
  NAME gluecodium
  GITHUB_REPOSITORY heremaps/gluecodium
  GIT_TAG 14.1.1
  DOWNLOAD_ONLY YES
)

list(INSERT CMAKE_MODULE_PATH 0 "${gluecodium_SOURCE_DIR}/cmake/modules")
include(gluecodium/Gluecodium)

# ---- Gluecodium + native library target (Greeter) ----
# Exported as CortexKernel::Greeter (see packageProject NAMESPACE below). project() stays CortexKernel.

set(_gluecodium_generators cpp)
if(ANDROID)
  list(APPEND _gluecodium_generators android)
endif()

if(ANDROID)
  add_library(Greeter SHARED "${CMAKE_CURRENT_SOURCE_DIR}/source/GreeterImpl.cpp")
  # Keep JNI name libcortexkernel.so / System.loadLibrary("CortexKernel")
  set_target_properties(Greeter PROPERTIES OUTPUT_NAME CortexKernel)
else()
  add_library(Greeter STATIC "${CMAKE_CURRENT_SOURCE_DIR}/source/GreeterImpl.cpp")
endif()

# Match the CPM tag; Gradle resolves `com.here.gluecodium:gluecodium` from mavenLocal after
# running `./gradlew publishToMavenLocal` in `${gluecodium_SOURCE_DIR}` (documented in README).
set_target_properties(Greeter PROPERTIES GLUECODIUM_VERSION "14.1.1")

gluecodium_generate(Greeter GENERATORS ${_gluecodium_generators})

gluecodium_target_lime_sources(
  Greeter
  PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/lime/Greeter.lime"
)

set_target_properties(Greeter PROPERTIES CXX_STANDARD 17)

if(ANDROID)
  set_target_properties(
    Greeter
    PROPERTIES
      GLUECODIUM_JAVA_NONNULL_ANNOTATION "androidx.annotation.NonNull"
      GLUECODIUM_JAVA_NULLABLE_ANNOTATION "androidx.annotation.Nullable"
      GLUECODIUM_JAVA_PACKAGE "com.cortexswarm"
  )
endif()

# being a cross-platform target, we enforce standards conformance on MSVC
target_compile_options(Greeter PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")

# Link dependencies
target_link_libraries(Greeter PRIVATE fmt::fmt)

file(GLOB_RECURSE headers CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h")

target_include_directories(
  Greeter
  PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
         $<INSTALL_INTERFACE:include/cortexkernel-${PROJECT_VERSION}>
)

# ---- Create an installable target ----
# this allows users to install and find the library via `find_package(Greeter)` → imported target CortexKernel::Greeter.

# PackageProject NAME must match add_library target; NAMESPACE is the CMake package prefix for exports.
packageProject(
  NAME Greeter
  VERSION ${PROJECT_VERSION}
  NAMESPACE CortexKernel
  BINARY_DIR ${PROJECT_BINARY_DIR}
  INCLUDE_DIR ${PROJECT_SOURCE_DIR}/include
  INCLUDE_DESTINATION include/cortexkernel-${PROJECT_VERSION}
  VERSION_HEADER "greeter/version.h"
  COMPATIBILITY SameMajorVersion
  DEPENDENCIES "fmt 10.2.1"
)
