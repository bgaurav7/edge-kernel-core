cmake_minimum_required(VERSION 3.14...3.22)

# ---- Project ----

# Note: update this to your new project's name and version
project(
  Greeter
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

# ---- Gluecodium + Greeter library ----

set(_gluecodium_generators cpp)
if(ANDROID)
  list(APPEND _gluecodium_generators android)
endif()

if(ANDROID)
  add_library(${PROJECT_NAME} SHARED "${CMAKE_CURRENT_SOURCE_DIR}/source/GreeterImpl.cpp")
else()
  add_library(${PROJECT_NAME} STATIC "${CMAKE_CURRENT_SOURCE_DIR}/source/GreeterImpl.cpp")
endif()

# Match the CPM tag; Gradle resolves `com.here.gluecodium:gluecodium` from mavenLocal after
# running `./gradlew publishToMavenLocal` in `${gluecodium_SOURCE_DIR}` (documented in README).
set_target_properties(${PROJECT_NAME} PROPERTIES GLUECODIUM_VERSION "14.1.1")

gluecodium_generate(${PROJECT_NAME} GENERATORS ${_gluecodium_generators})

gluecodium_target_lime_sources(
  ${PROJECT_NAME}
  PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/lime/Greeter.lime"
)

set_target_properties(${PROJECT_NAME} PROPERTIES CXX_STANDARD 17)

if(ANDROID)
  set_target_properties(
    ${PROJECT_NAME}
    PROPERTIES
      GLUECODIUM_JAVA_NONNULL_ANNOTATION "androidx.annotation.NonNull"
      GLUECODIUM_JAVA_NULLABLE_ANNOTATION "androidx.annotation.Nullable"
      GLUECODIUM_JAVA_PACKAGE "com.cortexswarm"
  )
endif()

# being a cross-platform target, we enforce standards conformance on MSVC
target_compile_options(${PROJECT_NAME} PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")

# Link dependencies
target_link_libraries(${PROJECT_NAME} PRIVATE fmt::fmt)

file(GLOB_RECURSE headers CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h")

target_include_directories(
  ${PROJECT_NAME}
  PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
         $<INSTALL_INTERFACE:include/${PROJECT_NAME}-${PROJECT_VERSION}>
)

# ---- Create an installable target ----
# this allows users to install and find the library via `find_package()`.

# the location where the project's version header will be placed should match the project's regular
# header paths
string(TOLOWER ${PROJECT_NAME}/version.h VERSION_HEADER_LOCATION)

packageProject(
  NAME ${PROJECT_NAME}
  VERSION ${PROJECT_VERSION}
  NAMESPACE ${PROJECT_NAME}
  BINARY_DIR ${PROJECT_BINARY_DIR}
  INCLUDE_DIR ${PROJECT_SOURCE_DIR}/include
  INCLUDE_DESTINATION include/${PROJECT_NAME}-${PROJECT_VERSION}
  VERSION_HEADER "${VERSION_HEADER_LOCATION}"
  COMPATIBILITY SameMajorVersion
  DEPENDENCIES "fmt 10.2.1"
)
