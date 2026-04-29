cmake_minimum_required(VERSION 3.14...3.22)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

project(CortexKernelStandalone LANGUAGES CXX)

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

# Pulls in the repo root CMakeLists: three targets (CortexKernelCore full gen,
# CortexKernelMemory + LiteRT MAIN_ONLY) linked below.
cpmaddpackage(NAME CortexKernel SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/../..)

# ---- Create standalone executable ----

file(GLOB sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)

add_executable(${PROJECT_NAME} ${sources})

set_target_properties(${PROJECT_NAME} PROPERTIES CXX_STANDARD 17 OUTPUT_NAME
                                                                 "CortexKernel")

# Same names as root CMake add_library targets (not PackageProject import
# names).
target_link_libraries(
  ${PROJECT_NAME}
  PRIVATE CortexKernelCore
          CortexKernelMemory
          CortexKernelAiLiteRtLm
          cxxopts)

target_include_directories(
  ${PROJECT_NAME}
  PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../src/ai/litertlm")

if(CK_WITH_LITERTLM)
  target_compile_definitions(${PROJECT_NAME} PRIVATE CK_WITH_LITERTLM=1)
  # litert_lm headers (absl, runtime/*) are PRIVATE to CortexKernelAiLiteRtLm;
  # propagate them here so main.cpp can include pool/lease/engine headers directly.
  get_target_property(_lm_incs litert_lm INTERFACE_INCLUDE_DIRECTORIES)
  get_target_property(_lm_opts litert_lm INTERFACE_COMPILE_OPTIONS)
  if(_lm_incs)
    target_include_directories(${PROJECT_NAME} PRIVATE ${_lm_incs})
  endif()
  if(_lm_opts)
    target_compile_options(${PROJECT_NAME} PRIVATE ${_lm_opts})
  endif()
endif()
