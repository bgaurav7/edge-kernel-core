cmake_minimum_required(VERSION 3.14...3.22)

include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/CkTestHelpers.cmake)

# ---- Cross-module (Core + Memory + optional AI) ----

add_executable(
  CortexKernelCrossModuleIntegrationTests
  main.cpp
  core_memory_flow.cpp
  memory_ai_flow.cpp
  full_pipeline.cpp
  gluecodium_boundary.cpp)

if(TEST_INSTALLED_VERSION)
  target_link_libraries(
    CortexKernelCrossModuleIntegrationTests
    PRIVATE doctest::doctest CortexKernel::CortexKernelCore
            CortexKernel::CortexKernelMemory
            CortexKernel::CortexKernelAiLiteRtLm
            CortexKernel::CortexKernelAiRuntime)
else()
  target_link_libraries(CortexKernelCrossModuleIntegrationTests
                        PRIVATE doctest::doctest ${_CK_CROSS_TEST_LIBS})
endif()

set_target_properties(CortexKernelCrossModuleIntegrationTests
                      PROPERTIES CXX_STANDARD 17)

target_include_directories(
  CortexKernelCrossModuleIntegrationTests
  PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../src/ai/litertlm"
          "${CMAKE_CURRENT_SOURCE_DIR}/..")

ck_test_standard_definitions(CortexKernelCrossModuleIntegrationTests)
ck_test_common_compile_options(CortexKernelCrossModuleIntegrationTests)

if(CK_WITH_LITERTLM)
  target_compile_definitions(CortexKernelCrossModuleIntegrationTests
                             PRIVATE CK_WITH_LITERTLM=1)
  target_link_libraries(CortexKernelCrossModuleIntegrationTests PRIVATE litert_lm)
  ck_test_apply_litert_lm_compile_options(CortexKernelCrossModuleIntegrationTests)
endif()

if(NOT CMAKE_CROSSCOMPILING)
  doctest_discover_tests(CortexKernelCrossModuleIntegrationTests)
endif()

ck_test_apply_sanitizers(CortexKernelCrossModuleIntegrationTests
                         "${_CK_CROSS_TEST_LIBS}")
ck_test_apply_coverage(CortexKernelCrossModuleIntegrationTests
                       "${_CK_CROSS_TEST_LIBS}")

# ---- AI-only LiteRT integration ----

add_executable(CortexKernelAiIntegrationTests integration_ai_main.cpp)

if(TEST_INSTALLED_VERSION)
  target_link_libraries(
    CortexKernelAiIntegrationTests
    PRIVATE doctest::doctest CortexKernel::CortexKernelCore
            CortexKernel::CortexKernelAiLiteRtLm
            CortexKernel::CortexKernelAiRuntime)
else()
  target_link_libraries(CortexKernelAiIntegrationTests
                        PRIVATE doctest::doctest ${_CK_AI_TEST_LIBS})
endif()

set_target_properties(CortexKernelAiIntegrationTests PROPERTIES CXX_STANDARD 17)

target_include_directories(
  CortexKernelAiIntegrationTests
  PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../src/ai/litertlm"
          "${CMAKE_CURRENT_SOURCE_DIR}/..")

ck_test_standard_definitions(CortexKernelAiIntegrationTests)
ck_test_common_compile_options(CortexKernelAiIntegrationTests)

if(CK_WITH_LITERTLM)
  target_compile_definitions(CortexKernelAiIntegrationTests PRIVATE CK_WITH_LITERTLM=1)
  target_link_libraries(CortexKernelAiIntegrationTests PRIVATE litert_lm)
  ck_test_apply_litert_lm_compile_options(CortexKernelAiIntegrationTests)
  target_sources(
    CortexKernelAiIntegrationTests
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
  doctest_discover_tests(CortexKernelAiIntegrationTests)
endif()

ck_test_apply_sanitizers(CortexKernelAiIntegrationTests "${_CK_AI_TEST_LIBS}")
ck_test_apply_coverage(CortexKernelAiIntegrationTests "${_CK_AI_TEST_LIBS}")
