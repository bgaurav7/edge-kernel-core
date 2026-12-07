cmake_minimum_required(VERSION 3.14...3.22)

project(EdgeKernelTestSuite LANGUAGES CXX)

# ---- Options ----

option(ENABLE_TEST_COVERAGE "Enable test coverage" OFF)
option(ENABLE_SANITIZERS
       "Build with AddressSanitizer + UndefinedBehaviorSanitizer" OFF)
option(TEST_INSTALLED_VERSION "Test the version found by find_package" OFF)
option(EDGEKERNEL_WITH_LITERTLM "Enable LiteRT-LM engine tests (requires real model)"
       ON)

set(EDGEKERNEL_TEST_ROOT_DIR ${CMAKE_CURRENT_LIST_DIR})

include(../cmake/tools.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/cmake/CkTestHelpers.cmake)
include(../cmake/CPM.cmake)

cpmaddpackage("gh:doctest/doctest@2.5.2")
cpmaddpackage("gh:TheLartians/Format.cmake@1.7.3")

if(TEST_INSTALLED_VERSION)
  find_package(EdgeKernelCore REQUIRED)
  find_package(EdgeKernelMemory REQUIRED)
  find_package(EdgeKernelAI REQUIRED)
  find_package(EdgeKernelAiRuntime REQUIRED)
else()
  cpmaddpackage(NAME EdgeKernel SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/..)
endif()

find_package(absl CONFIG)

file(READ "${CMAKE_CURRENT_LIST_DIR}/../CMakeLists.txt"
     _edgekernel_root_cmakelists)
if(NOT _edgekernel_root_cmakelists MATCHES
   "VERSION[ \t\r\n]+([0-9]+\\.[0-9]+\\.[0-9]+)")
  message(
    FATAL_ERROR
      "Could not parse semantic VERSION from ${CMAKE_CURRENT_LIST_DIR}/../CMakeLists.txt"
  )
endif()
set(_EDGEKERNEL_EXPECTED_REPO_VERSION "${CMAKE_MATCH_1}")

# Per-module link sets (ADR 002). Do not use one bundle for all test binaries.
set(_EDGEKERNEL_AI_TEST_LIBS EdgeKernelCore EdgeKernelAI EdgeKernelAiRuntime)
set(_EDGEKERNEL_MEMORY_TEST_LIBS EdgeKernelCore EdgeKernelMemory)
set(_EDGEKERNEL_CORE_TEST_LIBS EdgeKernelCore)
if(EDGEKERNEL_WITH_LITERTLM)
  list(APPEND _EDGEKERNEL_CORE_TEST_LIBS EdgeKernelAI EdgeKernelAiRuntime)
endif()
set(_EDGEKERNEL_CROSS_TEST_LIBS EdgeKernelCore EdgeKernelMemory
                      EdgeKernelAI EdgeKernelAiRuntime)

set(_EDGEKERNEL_ALL_PRODUCTION_LIBS ${_EDGEKERNEL_CROSS_TEST_LIBS})

edgekernel_test_apply_lib_warnings("${_EDGEKERNEL_ALL_PRODUCTION_LIBS}")

# A test that returns early prints "— skip..."; CTest then reports it as
# skipped instead of passed.
set(EDGEKERNEL_TEST_SKIP_REGEX "— skip")

# ---- EdgeKernelAiTests (no Memory) ----

add_executable(
  EdgeKernelAiTests
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/SessionCoordinatorTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/GlobalInferenceSchedulerTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/CancellationTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/SyncInferenceTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/GovernanceTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/ChatRequestPolicyTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/BootstrapIntegrationTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/SessionCloseTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/GpuHealthStateTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmHistoryTrackerTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmTokenEstimatorTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmHistoryTruncatorTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmEngineConfigJsonTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/ConnectorFactoryTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/ContentPartBuilderTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/ErrorMessagesTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/ChatCompletionContractTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/TextGenerationContractTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/ai/LiteRtLmMultimodalAcceleratorTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp)

if(TEST_INSTALLED_VERSION)
  target_link_libraries(
    EdgeKernelAiTests
    PRIVATE doctest::doctest EdgeKernel::EdgeKernelCore
            EdgeKernel::EdgeKernelAI
            EdgeKernel::EdgeKernelAiRuntime)
else()
  target_link_libraries(
    EdgeKernelAiTests PRIVATE doctest::doctest nlohmann_json::nlohmann_json
                              ${_EDGEKERNEL_AI_TEST_LIBS})
endif()

set_target_properties(EdgeKernelAiTests PROPERTIES CXX_STANDARD 20)
target_include_directories(
  EdgeKernelAiTests
  PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src/ai/litertlm"
          "${CMAKE_CURRENT_SOURCE_DIR}")
edgekernel_test_standard_definitions(EdgeKernelAiTests)
edgekernel_test_common_compile_options(EdgeKernelAiTests)

if(EDGEKERNEL_WITH_LITERTLM)
  target_compile_definitions(EdgeKernelAiTests PRIVATE EDGEKERNEL_WITH_LITERTLM=1)
  target_link_libraries(EdgeKernelAiTests PRIVATE litert_lm)
  edgekernel_test_apply_litert_lm_compile_options(EdgeKernelAiTests)
  target_sources(
    EdgeKernelAiTests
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

# ---- EdgeKernelMemoryTests (no AI) ----

add_executable(EdgeKernelMemoryTests
               ${CMAKE_CURRENT_SOURCE_DIR}/memory/inmemory/memory.cpp
               ${CMAKE_CURRENT_SOURCE_DIR}/memory_main.cpp)

if(TEST_INSTALLED_VERSION)
  target_link_libraries(
    EdgeKernelMemoryTests
    PRIVATE doctest::doctest EdgeKernel::EdgeKernelCore
            EdgeKernel::EdgeKernelMemory)
else()
  target_link_libraries(EdgeKernelMemoryTests PRIVATE doctest::doctest
                                                      ${_EDGEKERNEL_MEMORY_TEST_LIBS})
endif()

set_target_properties(EdgeKernelMemoryTests PROPERTIES CXX_STANDARD 20)
target_include_directories(EdgeKernelMemoryTests
                         PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
edgekernel_test_standard_definitions(EdgeKernelMemoryTests)
edgekernel_test_common_compile_options(EdgeKernelMemoryTests)

# ---- CTest ----

enable_testing()

include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
if(NOT CMAKE_CROSSCOMPILING)
  doctest_discover_tests(EdgeKernelAiTests PROPERTIES SKIP_REGULAR_EXPRESSION
                         "${EDGEKERNEL_TEST_SKIP_REGEX}")
  doctest_discover_tests(EdgeKernelMemoryTests PROPERTIES SKIP_REGULAR_EXPRESSION
                         "${EDGEKERNEL_TEST_SKIP_REGEX}")
endif()

edgekernel_test_apply_sanitizers(EdgeKernelAiTests "${_EDGEKERNEL_AI_TEST_LIBS}")
edgekernel_test_apply_sanitizers(EdgeKernelMemoryTests "${_EDGEKERNEL_MEMORY_TEST_LIBS}")

edgekernel_test_apply_coverage(EdgeKernelAiTests "${_EDGEKERNEL_AI_TEST_LIBS}")
edgekernel_test_apply_coverage(EdgeKernelMemoryTests "${_EDGEKERNEL_MEMORY_TEST_LIBS}")

add_subdirectory(integration)

# ---- EdgeMMEval (AI stack only) ----

if(EDGEKERNEL_WITH_LITERTLM)
  add_executable(EdgeKernelEdgeMMEvalTests edgemmeval/main.cpp
                                             edgemmeval/EdgeMMEvalTest.cpp)

  target_include_directories(
    EdgeKernelEdgeMMEvalTests
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/testutil
            ${CMAKE_CURRENT_SOURCE_DIR}/edgemmeval
            ${CMAKE_CURRENT_SOURCE_DIR}/../src/ai/litertlm)

  target_link_libraries(EdgeKernelEdgeMMEvalTests
                        PRIVATE doctest::doctest ${_EDGEKERNEL_AI_TEST_LIBS} litert_lm)

  target_compile_definitions(EdgeKernelEdgeMMEvalTests
                             PRIVATE EDGEKERNEL_WITH_LITERTLM=1)
  set_target_properties(EdgeKernelEdgeMMEvalTests PROPERTIES CXX_STANDARD 20)
  edgekernel_test_common_compile_options(EdgeKernelEdgeMMEvalTests)
  edgekernel_test_apply_litert_lm_compile_options(EdgeKernelEdgeMMEvalTests)
  edgekernel_test_apply_sanitizers(EdgeKernelEdgeMMEvalTests "${_EDGEKERNEL_AI_TEST_LIBS}")

  if(NOT CMAKE_CROSSCOMPILING)
    add_test(
      NAME EdgeMMEvalTests
      COMMAND EdgeKernelEdgeMMEvalTests
      WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
    set_tests_properties(EdgeMMEvalTests PROPERTIES LABELS "edgemmeval")
  endif()
endif()
