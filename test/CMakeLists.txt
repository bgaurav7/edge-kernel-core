cmake_minimum_required(VERSION 3.14...3.22)

project(CortexKernelTestSuite LANGUAGES CXX)

# ---- Options ----

option(ENABLE_TEST_COVERAGE "Enable test coverage" OFF)
option(ENABLE_SANITIZERS
       "Build with AddressSanitizer + UndefinedBehaviorSanitizer" OFF)
option(TEST_INSTALLED_VERSION "Test the version found by find_package" OFF)
option(CK_WITH_LITERTLM "Enable LiteRT-LM engine tests (requires real model)"
       ON)

set(CK_TEST_ROOT_DIR ${CMAKE_CURRENT_LIST_DIR})

include(../cmake/tools.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/cmake/CkTestHelpers.cmake)
include(../cmake/CPM.cmake)

cpmaddpackage("gh:doctest/doctest@2.5.2")
cpmaddpackage("gh:TheLartians/Format.cmake@1.7.3")

if(TEST_INSTALLED_VERSION)
  find_package(CortexKernelCore REQUIRED)
  find_package(CortexKernelMemory REQUIRED)
  find_package(CortexKernelAiLiteRtLm REQUIRED)
  find_package(CortexKernelAiRuntime REQUIRED)
else()
  cpmaddpackage(NAME CortexKernel SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/..)
endif()

find_package(absl CONFIG)

file(READ "${CMAKE_CURRENT_LIST_DIR}/../CMakeLists.txt"
     _cortexkernel_root_cmakelists)
if(NOT _cortexkernel_root_cmakelists MATCHES
   "VERSION[ \t\r\n]+([0-9]+\\.[0-9]+\\.[0-9]+)")
  message(
    FATAL_ERROR
      "Could not parse semantic VERSION from ${CMAKE_CURRENT_LIST_DIR}/../CMakeLists.txt"
  )
endif()
set(_CK_EXPECTED_REPO_VERSION "${CMAKE_MATCH_1}")

# Per-module link sets (ADR 002). Do not use one bundle for all test binaries.
set(_CK_AI_TEST_LIBS CortexKernelCore CortexKernelAiLiteRtLm CortexKernelAiRuntime)
set(_CK_MEMORY_TEST_LIBS CortexKernelCore CortexKernelMemory)
set(_CK_CORE_TEST_LIBS CortexKernelCore)
if(CK_WITH_LITERTLM)
  list(APPEND _CK_CORE_TEST_LIBS CortexKernelAiLiteRtLm CortexKernelAiRuntime)
endif()
set(_CK_CROSS_TEST_LIBS CortexKernelCore CortexKernelMemory
                      CortexKernelAiLiteRtLm CortexKernelAiRuntime)

set(_CK_ALL_PRODUCTION_LIBS ${_CK_CROSS_TEST_LIBS})

ck_test_apply_lib_warnings("${_CK_ALL_PRODUCTION_LIBS}")

# ---- CortexKernelAiTests (no Memory) ----

add_executable(
  CortexKernelAiTests
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/SessionCoordinatorTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/GlobalInferenceSchedulerTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/GovernanceTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/ChatRequestPolicyTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/ModelOrchestratorTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/RuntimeModelPoolTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/RuntimeModelPoolConcurrencyTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/BootstrapIntegrationTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ai/runtime/GpuHealthStateTest.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../src/ai/llamacpp/LlamaCppBackendAdapter.cpp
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
    CortexKernelAiTests
    PRIVATE doctest::doctest CortexKernel::CortexKernelCore
            CortexKernel::CortexKernelAiLiteRtLm
            CortexKernel::CortexKernelAiRuntime)
else()
  target_link_libraries(CortexKernelAiTests PRIVATE doctest::doctest
                                                    ${_CK_AI_TEST_LIBS})
endif()

set_target_properties(CortexKernelAiTests PROPERTIES CXX_STANDARD 20)
target_include_directories(
  CortexKernelAiTests
  PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src/ai/litertlm"
          "${CMAKE_CURRENT_SOURCE_DIR}")
ck_test_standard_definitions(CortexKernelAiTests)
ck_test_common_compile_options(CortexKernelAiTests)

if(CK_WITH_LITERTLM)
  target_compile_definitions(CortexKernelAiTests PRIVATE CK_WITH_LITERTLM=1)
  target_link_libraries(CortexKernelAiTests PRIVATE litert_lm)
  ck_test_apply_litert_lm_compile_options(CortexKernelAiTests)
  target_sources(
    CortexKernelAiTests
    PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/ai/litertlm/LiteRtLmConnectorTest.cpp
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

# ---- CortexKernelMemoryTests (no AI) ----

add_executable(CortexKernelMemoryTests
               ${CMAKE_CURRENT_SOURCE_DIR}/memory/inmemory/memory.cpp
               ${CMAKE_CURRENT_SOURCE_DIR}/memory_main.cpp)

if(TEST_INSTALLED_VERSION)
  target_link_libraries(
    CortexKernelMemoryTests
    PRIVATE doctest::doctest CortexKernel::CortexKernelCore
            CortexKernel::CortexKernelMemory)
else()
  target_link_libraries(CortexKernelMemoryTests PRIVATE doctest::doctest
                                                      ${_CK_MEMORY_TEST_LIBS})
endif()

set_target_properties(CortexKernelMemoryTests PROPERTIES CXX_STANDARD 20)
target_include_directories(CortexKernelMemoryTests
                         PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
ck_test_standard_definitions(CortexKernelMemoryTests)
ck_test_common_compile_options(CortexKernelMemoryTests)

# ---- CortexKernelCoreTests (glue smoke, no Memory / AI) ----

add_executable(CortexKernelCoreTests
               ${CMAKE_CURRENT_SOURCE_DIR}/core/kernel/kernel.cpp
               ${CMAKE_CURRENT_SOURCE_DIR}/core_main.cpp)

if(TEST_INSTALLED_VERSION)
  target_link_libraries(CortexKernelCoreTests
                        PRIVATE doctest::doctest CortexKernel::CortexKernelCore)
else()
  target_link_libraries(CortexKernelCoreTests PRIVATE doctest::doctest
                                                      ${_CK_CORE_TEST_LIBS})
endif()

set_target_properties(CortexKernelCoreTests PROPERTIES CXX_STANDARD 20)
target_include_directories(CortexKernelCoreTests
                         PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
ck_test_standard_definitions(CortexKernelCoreTests)
ck_test_common_compile_options(CortexKernelCoreTests)

# ---- CTest ----

enable_testing()

include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
if(NOT CMAKE_CROSSCOMPILING)
  doctest_discover_tests(CortexKernelAiTests)
  doctest_discover_tests(CortexKernelMemoryTests)
  doctest_discover_tests(CortexKernelCoreTests)
endif()

ck_test_apply_sanitizers(CortexKernelAiTests "${_CK_AI_TEST_LIBS}")
ck_test_apply_sanitizers(CortexKernelMemoryTests "${_CK_MEMORY_TEST_LIBS}")
ck_test_apply_sanitizers(CortexKernelCoreTests "${_CK_CORE_TEST_LIBS}")

ck_test_apply_coverage(CortexKernelAiTests "${_CK_AI_TEST_LIBS}")
ck_test_apply_coverage(CortexKernelMemoryTests "${_CK_MEMORY_TEST_LIBS}")
ck_test_apply_coverage(CortexKernelCoreTests "${_CK_CORE_TEST_LIBS}")

add_subdirectory(integration)

# ---- EdgeMMEval (AI stack only) ----

if(CK_WITH_LITERTLM)
  add_executable(CortexKernelEdgeMMEvalTests edgemmeval/main.cpp
                                             edgemmeval/EdgeMMEvalTest.cpp)

  target_include_directories(
    CortexKernelEdgeMMEvalTests
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/testutil
            ${CMAKE_CURRENT_SOURCE_DIR}/edgemmeval
            ${CMAKE_CURRENT_SOURCE_DIR}/../src/ai/litertlm)

  target_link_libraries(CortexKernelEdgeMMEvalTests
                        PRIVATE doctest::doctest ${_CK_AI_TEST_LIBS} litert_lm)

  target_compile_definitions(CortexKernelEdgeMMEvalTests
                             PRIVATE CK_WITH_LITERTLM=1)
  set_target_properties(CortexKernelEdgeMMEvalTests PROPERTIES CXX_STANDARD 20)
  ck_test_common_compile_options(CortexKernelEdgeMMEvalTests)
  ck_test_apply_litert_lm_compile_options(CortexKernelEdgeMMEvalTests)
  ck_test_apply_sanitizers(CortexKernelEdgeMMEvalTests "${_CK_AI_TEST_LIBS}")

  if(NOT CMAKE_CROSSCOMPILING)
    add_test(
      NAME EdgeMMEvalTests
      COMMAND CortexKernelEdgeMMEvalTests
      WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
    set_tests_properties(EdgeMMEvalTests PROPERTIES LABELS "edgemmeval")
  endif()
endif()
