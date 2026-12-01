cmake_minimum_required(VERSION 3.14...3.22)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

project(LiteKernelStandalone LANGUAGES CXX)

# --- Import tools ----

include(${CMAKE_CURRENT_LIST_DIR}/../../cmake/tools.cmake)

# ---- Dependencies ----

include(${CMAKE_CURRENT_LIST_DIR}/../../cmake/CPM.cmake)

cpmaddpackage(
  GITHUB_REPOSITORY
  jarro2783/cxxopts
  VERSION
  3.0.0
  OPTIONS
  "CXXOPTS_BUILD_EXAMPLES NO"
  "CXXOPTS_BUILD_TESTS NO"
  "CXXOPTS_ENABLE_INSTALL YES")

# Pulls in the repo root CMakeLists: three targets (LiteKernelCore full gen,
# LiteKernelMemory + LiteRT MAIN_ONLY) linked below.
cpmaddpackage(NAME LiteKernel SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/../..)

file(READ "${CMAKE_CURRENT_LIST_DIR}/../../CMakeLists.txt" _litekernel_root_cmakelists)
if(_litekernel_root_cmakelists MATCHES "VERSION[ \t\r\n]+([0-9]+\\.[0-9]+\\.[0-9]+)")
  set(_LITEKERNEL_PACKAGE_VERSION "${CMAKE_MATCH_1}")
else()
  set(_LITEKERNEL_PACKAGE_VERSION "unknown")
endif()

# ---- Create standalone executable ----

file(GLOB sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)

add_executable(${PROJECT_NAME} ${sources})

set_target_properties(${PROJECT_NAME} PROPERTIES CXX_STANDARD 17 OUTPUT_NAME
                                                                 "LiteKernel")

target_compile_definitions(${PROJECT_NAME} PRIVATE
    LITEKERNEL_VERSION="${_LITEKERNEL_PACKAGE_VERSION}")

# Same names as root CMake add_library targets (not PackageProject import
# names).
target_link_libraries(
  ${PROJECT_NAME}
  PRIVATE LiteKernelCore
          LiteKernelMemory
          LiteKernelAI
          cxxopts
          nlohmann_json::nlohmann_json)

