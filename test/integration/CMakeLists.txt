cmake_minimum_required(VERSION 3.14...3.22)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/CkTestHelpers.cmake)

# ---- Cross-module (Core + Memory + optional AI) ----

add_executable(
  LiteKernelCrossModuleIntegrationTests
  main.cpp
  core_memory_flow.cpp
  memory_ai_flow.cpp
  full_pipeline.cpp
  gluecodium_boundary.cpp)

if(TEST_INSTALLED_VERSION)
  target_link_libraries(
    LiteKernelCrossModuleIntegrationTests
    PRIVATE doctest::doctest LiteKernel::LiteKernelCore
            LiteKernel::LiteKernelMemory
            LiteKernel::LiteKernelAI
            LiteKernel::LiteKernelAiRuntime)
else()
  target_link_libraries(LiteKernelCrossModuleIntegrationTests
                        PRIVATE doctest::doctest ${_LITEKERNEL_CROSS_TEST_LIBS})
endif()

set_target_properties(LiteKernelCrossModuleIntegrationTests
                      PROPERTIES CXX_STANDARD 17)

target_include_directories(
  LiteKernelCrossModuleIntegrationTests
  PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../src/ai/litertlm"
          "${CMAKE_CURRENT_SOURCE_DIR}/..")

litekernel_test_standard_definitions(LiteKernelCrossModuleIntegrationTests)
litekernel_test_common_compile_options(LiteKernelCrossModuleIntegrationTests)

if(LITEKERNEL_WITH_LITERTLM)
  target_compile_definitions(LiteKernelCrossModuleIntegrationTests
                             PRIVATE LITEKERNEL_WITH_LITERTLM=1)
  target_link_libraries(LiteKernelCrossModuleIntegrationTests PRIVATE litert_lm)
  litekernel_test_apply_litert_lm_compile_options(LiteKernelCrossModuleIntegrationTests)
endif()

if(NOT CMAKE_CROSSCOMPILING)
  doctest_discover_tests(LiteKernelCrossModuleIntegrationTests PROPERTIES SKIP_REGULAR_EXPRESSION
                         "${LITEKERNEL_TEST_SKIP_REGEX}")
endif()

litekernel_test_apply_sanitizers(LiteKernelCrossModuleIntegrationTests
                         "${_LITEKERNEL_CROSS_TEST_LIBS}")
litekernel_test_apply_coverage(LiteKernelCrossModuleIntegrationTests
                       "${_LITEKERNEL_CROSS_TEST_LIBS}")

# ---- AI-only LiteRT integration ----

add_executable(LiteKernelAiIntegrationTests integration_ai_main.cpp)

if(TEST_INSTALLED_VERSION)
  target_link_libraries(
    LiteKernelAiIntegrationTests
    PRIVATE doctest::doctest LiteKernel::LiteKernelCore
            LiteKernel::LiteKernelAI
            LiteKernel::LiteKernelAiRuntime)
else()
  target_link_libraries(LiteKernelAiIntegrationTests
                        PRIVATE doctest::doctest ${_LITEKERNEL_AI_TEST_LIBS})
endif()

set_target_properties(LiteKernelAiIntegrationTests PROPERTIES CXX_STANDARD 17)

target_include_directories(
  LiteKernelAiIntegrationTests
  PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../src/ai/litertlm"
          "${CMAKE_CURRENT_SOURCE_DIR}/..")

litekernel_test_standard_definitions(LiteKernelAiIntegrationTests)
litekernel_test_common_compile_options(LiteKernelAiIntegrationTests)

if(LITEKERNEL_WITH_LITERTLM)
  target_compile_definitions(LiteKernelAiIntegrationTests PRIVATE LITEKERNEL_WITH_LITERTLM=1)
  target_link_libraries(LiteKernelAiIntegrationTests PRIVATE litert_lm)
  litekernel_test_apply_litert_lm_compile_options(LiteKernelAiIntegrationTests)
  target_sources(
    LiteKernelAiIntegrationTests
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
  doctest_discover_tests(LiteKernelAiIntegrationTests PROPERTIES SKIP_REGULAR_EXPRESSION
                         "${LITEKERNEL_TEST_SKIP_REGEX}")
endif()

litekernel_test_apply_sanitizers(LiteKernelAiIntegrationTests "${_LITEKERNEL_AI_TEST_LIBS}")
litekernel_test_apply_coverage(LiteKernelAiIntegrationTests "${_LITEKERNEL_AI_TEST_LIBS}")
