cmake_minimum_required(VERSION 3.14...3.22)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/CkTestHelpers.cmake)

# ---- Cross-module (Core + Memory + optional AI) ----

add_executable(
  EdgeKernelCrossModuleIntegrationTests
  main.cpp
  core_memory_flow.cpp
  memory_ai_flow.cpp
  full_pipeline.cpp
  gluecodium_boundary.cpp)

if(TEST_INSTALLED_VERSION)
  target_link_libraries(
    EdgeKernelCrossModuleIntegrationTests
    PRIVATE doctest::doctest EdgeKernel::EdgeKernelCore
            EdgeKernel::EdgeKernelMemory
            EdgeKernel::EdgeKernelAI
            EdgeKernel::EdgeKernelAiRuntime)
else()
  target_link_libraries(EdgeKernelCrossModuleIntegrationTests
                        PRIVATE doctest::doctest ${_EDGEKERNEL_CROSS_TEST_LIBS})
endif()

set_target_properties(EdgeKernelCrossModuleIntegrationTests
                      PROPERTIES CXX_STANDARD 17)

target_include_directories(
  EdgeKernelCrossModuleIntegrationTests
  PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../src/ai/litertlm"
          "${CMAKE_CURRENT_SOURCE_DIR}/..")

edgekernel_test_standard_definitions(EdgeKernelCrossModuleIntegrationTests)
edgekernel_test_common_compile_options(EdgeKernelCrossModuleIntegrationTests)

if(EDGEKERNEL_WITH_LITERTLM)
  target_compile_definitions(EdgeKernelCrossModuleIntegrationTests
                             PRIVATE EDGEKERNEL_WITH_LITERTLM=1)
  target_link_libraries(EdgeKernelCrossModuleIntegrationTests PRIVATE litert_lm)
  edgekernel_test_apply_litert_lm_compile_options(EdgeKernelCrossModuleIntegrationTests)
endif()

if(NOT CMAKE_CROSSCOMPILING)
  doctest_discover_tests(EdgeKernelCrossModuleIntegrationTests PROPERTIES SKIP_REGULAR_EXPRESSION
                         "${EDGEKERNEL_TEST_SKIP_REGEX}")
endif()

edgekernel_test_apply_sanitizers(EdgeKernelCrossModuleIntegrationTests
                         "${_EDGEKERNEL_CROSS_TEST_LIBS}")
edgekernel_test_apply_coverage(EdgeKernelCrossModuleIntegrationTests
                       "${_EDGEKERNEL_CROSS_TEST_LIBS}")

# ---- AI-only LiteRT integration ----

add_executable(EdgeKernelAiIntegrationTests integration_ai_main.cpp)

if(TEST_INSTALLED_VERSION)
  target_link_libraries(
    EdgeKernelAiIntegrationTests
    PRIVATE doctest::doctest EdgeKernel::EdgeKernelCore
            EdgeKernel::EdgeKernelAI
            EdgeKernel::EdgeKernelAiRuntime)
else()
  target_link_libraries(EdgeKernelAiIntegrationTests
                        PRIVATE doctest::doctest ${_EDGEKERNEL_AI_TEST_LIBS})
endif()

set_target_properties(EdgeKernelAiIntegrationTests PROPERTIES CXX_STANDARD 17)

target_include_directories(
  EdgeKernelAiIntegrationTests
  PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../src/ai/litertlm"
          "${CMAKE_CURRENT_SOURCE_DIR}/..")

edgekernel_test_standard_definitions(EdgeKernelAiIntegrationTests)
edgekernel_test_common_compile_options(EdgeKernelAiIntegrationTests)

if(EDGEKERNEL_WITH_LITERTLM)
  target_compile_definitions(EdgeKernelAiIntegrationTests PRIVATE EDGEKERNEL_WITH_LITERTLM=1)
  target_link_libraries(EdgeKernelAiIntegrationTests PRIVATE litert_lm)
  edgekernel_test_apply_litert_lm_compile_options(EdgeKernelAiIntegrationTests)
  target_sources(
    EdgeKernelAiIntegrationTests
    PRIVATE
      litertlm/ChatCompletionIntegrationTest.cpp
      litertlm/StreamingIntegrationTest.cpp
      litertlm/ToolCallingIntegrationTest.cpp
      litertlm/MultimodalIntegrationTest.cpp
      litertlm/SessionReuseTest.cpp
      litertlm/TextGenerationIntegrationTest.cpp
      litertlm/BudgetGuardIntegrationTest.cpp
      litertlm/CancelIntegrationTest.cpp)
endif()

if(NOT CMAKE_CROSSCOMPILING)
  doctest_discover_tests(EdgeKernelAiIntegrationTests PROPERTIES SKIP_REGULAR_EXPRESSION
                         "${EDGEKERNEL_TEST_SKIP_REGEX}")
endif()

edgekernel_test_apply_sanitizers(EdgeKernelAiIntegrationTests "${_EDGEKERNEL_AI_TEST_LIBS}")
edgekernel_test_apply_coverage(EdgeKernelAiIntegrationTests "${_EDGEKERNEL_AI_TEST_LIBS}")
