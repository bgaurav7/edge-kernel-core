cmake_minimum_required(VERSION 3.14...3.22)

project(LiteKernelTestSuite LANGUAGES CXX)

# ---- Options ----

option(ENABLE_TEST_COVERAGE "Enable test coverage" OFF)
option(ENABLE_SANITIZERS
       "Build with AddressSanitizer + UndefinedBehaviorSanitizer" OFF)
option(TEST_INSTALLED_VERSION "Test the version found by find_package" OFF)
option(LITEKERNEL_WITH_LITERTLM "Enable LiteRT-LM engine tests (requires real model)"
       ON)

set(LITEKERNEL_TEST_ROOT_DIR ${CMAKE_CURRENT_LIST_DIR})

include(../cmake/tools.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/cmake/CkTestHelpers.cmake)
include(../cmake/CPM.cmake)

cpmaddpackage("gh:doctest/doctest@2.5.2")
cpmaddpackage("gh:TheLartians/Format.cmake@1.7.3")

if(TEST_INSTALLED_VERSION)
  find_package(LiteKernelCore REQUIRED)
  find_package(LiteKernelMemory REQUIRED)
  find_package(LiteKernelAI REQUIRED)
  find_package(LiteKernelAiRuntime REQUIRED)
else()
  cpmaddpackage(NAME LiteKernel SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/..)
endif()

find_package(absl CONFIG)

file(READ "${CMAKE_CURRENT_LIST_DIR}/../CMakeLists.txt"
     _litekernel_root_cmakelists)
if(NOT _litekernel_root_cmakelists MATCHES
   "VERSION[ \t\r\n]+([0-9]+\\.[0-9]+\\.[0-9]+)")
  message(
    FATAL_ERROR
      "Could not parse semantic VERSION from ${CMAKE_CURRENT_LIST_DIR}/../CMakeLists.txt"
  )
endif()
set(_LITEKERNEL_EXPECTED_REPO_VERSION "${CMAKE_MATCH_1}")

# Per-module link sets (ADR 002). Do not use one bundle for all test binaries.
set(_LITEKERNEL_AI_TEST_LIBS LiteKernelCore LiteKernelAI LiteKernelAiRuntime)
set(_LITEKERNEL_MEMORY_TEST_LIBS LiteKernelCore LiteKernelMemory)
set(_LITEKERNEL_CORE_TEST_LIBS LiteKernelCore)
if(LITEKERNEL_WITH_LITERTLM)
  list(APPEND _LITEKERNEL_CORE_TEST_LIBS LiteKernelAI LiteKernelAiRuntime)
endif()
set(_LITEKERNEL_CROSS_TEST_LIBS LiteKernelCore LiteKernelMemory
                      LiteKernelAI LiteKernelAiRuntime)

set(_LITEKERNEL_ALL_PRODUCTION_LIBS ${_LITEKERNEL_CROSS_TEST_LIBS})

litekernel_test_apply_lib_warnings("${_LITEKERNEL_ALL_PRODUCTION_LIBS}")

# A test that returns early prints "— skip..."; CTest then reports it as
# skipped instead of passed.
set(LITEKERNEL_TEST_SKIP_REGEX "— skip")

# ---- LiteKernelAiTests (no Memory) ----

add_executable(
  LiteKernelAiTests
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/SessionCoordinatorTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/GlobalInferenceSchedulerTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/CancellationTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/SyncInferenceTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/GovernanceTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/ChatRequestPolicyTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/BootstrapIntegrationTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/GpuHealthStateTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmHistoryTrackerTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmTokenEstimatorTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmHistoryTruncatorTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/ConnectorFactoryTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/ContentPartBuilderTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/ErrorMessagesTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/ChatCompletionContractTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/TextGenerationContractTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/LiteRtLmMultimodalAcceleratorTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp)

if(TEST_INSTALLED_VERSION)
  target_link_libraries(
    LiteKernelAiTests
    PRIVATE doctest::doctest LiteKernel::LiteKernelCore
            LiteKernel::LiteKernelAI
            LiteKernel::LiteKernelAiRuntime)
else()
  target_link_libraries(LiteKernelAiTests PRIVATE doctest::doctest
                                                    ${_LITEKERNEL_AI_TEST_LIBS})
endif()

set_target_properties(LiteKernelAiTests PROPERTIES CXX_STANDARD 20)
target_include_directories(
  LiteKernelAiTests
  PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src/ai/litertlm"
          "${CMAKE_CURRENT_SOURCE_DIR}")
litekernel_test_standard_definitions(LiteKernelAiTests)
litekernel_test_common_compile_options(LiteKernelAiTests)

if(LITEKERNEL_WITH_LITERTLM)
  target_compile_definitions(LiteKernelAiTests PRIVATE LITEKERNEL_WITH_LITERTLM=1)
  target_link_libraries(LiteKernelAiTests PRIVATE litert_lm)
  litekernel_test_apply_litert_lm_compile_options(LiteKernelAiTests)
  target_sources(
    LiteKernelAiTests
    PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmEnginePoolTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmStreamCancelTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmEngineFallbackTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmGpuBackendTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmChatMappingTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmConstraintMappingTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmStreamingContextTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmMultimodalMappingTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmToolMappingTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmBackendCompatibilityTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmTextGenerationTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmBackendResolverTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmModalityStrippingTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmModelFamilyTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmModelDefaultsTest.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmResponsePostProcessorTest.cpp)
endif()

# ---- LiteKernelMemoryTests (no AI) ----

add_executable(LiteKernelMemoryTests
               ${CMAKE_CURRENT_SOURCE_DIR}/memory/inmemory/memory.cpp
               ${CMAKE_CURRENT_SOURCE_DIR}/memory_main.cpp)

if(TEST_INSTALLED_VERSION)
  target_link_libraries(
    LiteKernelMemoryTests
    PRIVATE doctest::doctest LiteKernel::LiteKernelCore
            LiteKernel::LiteKernelMemory)
else()
  target_link_libraries(LiteKernelMemoryTests PRIVATE doctest::doctest
                                                      ${_LITEKERNEL_MEMORY_TEST_LIBS})
endif()

set_target_properties(LiteKernelMemoryTests PROPERTIES CXX_STANDARD 20)
target_include_directories(LiteKernelMemoryTests
                         PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
litekernel_test_standard_definitions(LiteKernelMemoryTests)
litekernel_test_common_compile_options(LiteKernelMemoryTests)

# ---- CTest ----

enable_testing()

include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
if(NOT CMAKE_CROSSCOMPILING)
  doctest_discover_tests(LiteKernelAiTests PROPERTIES SKIP_REGULAR_EXPRESSION
                         "${LITEKERNEL_TEST_SKIP_REGEX}")
  doctest_discover_tests(LiteKernelMemoryTests PROPERTIES SKIP_REGULAR_EXPRESSION
                         "${LITEKERNEL_TEST_SKIP_REGEX}")
endif()

litekernel_test_apply_sanitizers(LiteKernelAiTests "${_LITEKERNEL_AI_TEST_LIBS}")
litekernel_test_apply_sanitizers(LiteKernelMemoryTests "${_LITEKERNEL_MEMORY_TEST_LIBS}")

litekernel_test_apply_coverage(LiteKernelAiTests "${_LITEKERNEL_AI_TEST_LIBS}")
litekernel_test_apply_coverage(LiteKernelMemoryTests "${_LITEKERNEL_MEMORY_TEST_LIBS}")

add_subdirectory(integration)

# ---- EdgeMMEval (AI stack only) ----

if(LITEKERNEL_WITH_LITERTLM)
  add_executable(LiteKernelEdgeMMEvalTests edgemmeval/main.cpp
                                             edgemmeval/EdgeMMEvalTest.cpp)

  target_include_directories(
    LiteKernelEdgeMMEvalTests
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/testutil
            ${CMAKE_CURRENT_SOURCE_DIR}/edgemmeval
            ${CMAKE_CURRENT_SOURCE_DIR}/../src/ai/litertlm)

  target_link_libraries(LiteKernelEdgeMMEvalTests
                        PRIVATE doctest::doctest ${_LITEKERNEL_AI_TEST_LIBS} litert_lm)

  target_compile_definitions(LiteKernelEdgeMMEvalTests
                             PRIVATE LITEKERNEL_WITH_LITERTLM=1)
  set_target_properties(LiteKernelEdgeMMEvalTests PROPERTIES CXX_STANDARD 20)
  litekernel_test_common_compile_options(LiteKernelEdgeMMEvalTests)
  litekernel_test_apply_litert_lm_compile_options(LiteKernelEdgeMMEvalTests)
  litekernel_test_apply_sanitizers(LiteKernelEdgeMMEvalTests "${_LITEKERNEL_AI_TEST_LIBS}")

  if(NOT CMAKE_CROSSCOMPILING)
    add_test(
      NAME EdgeMMEvalTests
      COMMAND LiteKernelEdgeMMEvalTests
      WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
    set_tests_properties(EdgeMMEvalTests PROPERTIES LABELS "edgemmeval")
  endif()
endif()
