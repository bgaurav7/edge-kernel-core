cmake_minimum_required(VERSION 3.14...3.22)

project(CortexKernelTests LANGUAGES CXX)

# ---- Options ----

option(ENABLE_TEST_COVERAGE "Enable test coverage" OFF)
option(TEST_INSTALLED_VERSION "Test the version found by find_package" OFF)

# --- Import tools ----

include(../cmake/tools.cmake)

# ---- Dependencies ----

include(../cmake/CPM.cmake)

cpmaddpackage("gh:doctest/doctest@2.5.2")
cpmaddpackage("gh:TheLartians/Format.cmake@1.7.3")

if(TEST_INSTALLED_VERSION)
  # Same install prefix for all three (cmake --install …). Order matches dependency chain.
  find_package(CortexKernel REQUIRED)
  find_package(CortexKernelGreeter REQUIRED)
  find_package(CortexKernelConnectorsLiteRT REQUIRED)
else()
  # CortexKernel: full Gluecodium; CortexKernelGreeter + CortexKernelConnectorsLiteRT: MAIN_ONLY, link CortexKernel.
  cpmaddpackage(NAME CortexKernel SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/..)
endif()

# Single source of truth for semver: root project(VERSION …) in ../CMakeLists.txt (keep on one line as shown).
file(READ "${CMAKE_CURRENT_LIST_DIR}/../CMakeLists.txt" _cortexkernel_root_cmakelists)
if(NOT _cortexkernel_root_cmakelists MATCHES
   "VERSION[ \t\r\n]+([0-9]+\\.[0-9]+\\.[0-9]+)")
  message(
    FATAL_ERROR
    "Could not parse semantic VERSION from ${CMAKE_CURRENT_LIST_DIR}/../CMakeLists.txt")
endif()
set(_CK_EXPECTED_REPO_VERSION "${CMAKE_MATCH_1}")

# In-tree native targets (same order as link line: primary → Greeter → LiteRT).
set(_CK_TEST_LIBS CortexKernel CortexKernelGreeter CortexKernelConnectorsLiteRT)

# ---- Create binary ----

file(GLOB sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/source/*.cpp)
add_executable(${PROJECT_NAME} ${sources})
if(TEST_INSTALLED_VERSION)
  target_link_libraries(
    ${PROJECT_NAME}
    PRIVATE doctest::doctest CortexKernel::CortexKernel
            CortexKernel::CortexKernelGreeter CortexKernel::CortexKernelConnectorsLiteRT)
else()
  target_link_libraries(
    ${PROJECT_NAME}
    PRIVATE doctest::doctest ${_CK_TEST_LIBS})
endif()
set_target_properties(${PROJECT_NAME} PROPERTIES CXX_STANDARD 17)

target_compile_definitions(
  ${PROJECT_NAME}
  PRIVATE "CORTEX_KERNEL_EXPECTED_VERSION=\"${_CK_EXPECTED_REPO_VERSION}\"")

# Warnings: apply the same flags to every in-tree library (not the test exe).
if(NOT TEST_INSTALLED_VERSION)
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR CMAKE_CXX_COMPILER_ID MATCHES "GNU")
    foreach(_lib IN LISTS _CK_TEST_LIBS)
      target_compile_options(${_lib} PUBLIC -Wall -Wpedantic -Wextra -Werror)
    endforeach()
  elseif(MSVC)
    foreach(_lib IN LISTS _CK_TEST_LIBS)
      target_compile_options(${_lib} PUBLIC /W4 /WX)
    endforeach()
    target_compile_definitions(${PROJECT_NAME}
                               PUBLIC DOCTEST_CONFIG_USE_STD_HEADERS)
  endif()
endif()

# ---- Add CortexKernelTests ----

enable_testing()

include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
doctest_discover_tests(${PROJECT_NAME})

# Code coverage: same instrumentation on all three in-tree libraries.
if(ENABLE_TEST_COVERAGE AND NOT TEST_INSTALLED_VERSION)
  foreach(_lib IN LISTS _CK_TEST_LIBS)
    target_compile_options(${_lib} PUBLIC -O0 -g -fprofile-arcs -ftest-coverage)
    target_link_options(${_lib} PUBLIC -fprofile-arcs -ftest-coverage)
  endforeach()
endif()
