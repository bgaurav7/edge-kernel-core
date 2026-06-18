if(ANDROID)
  add_library(CortexKernelCore SHARED kernel/CortexKernelImpl.cpp
                                      ai/Base64.cpp
                                      ai/ContentPartBuilder.cpp
                                      ai/ToolCalling.cpp)
  target_link_options(CortexKernelCore PRIVATE "LINKER:-z,max-page-size=16384")
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
  add_library(CortexKernelCore SHARED kernel/CortexKernelImpl.cpp
                                      ai/Base64.cpp
                                      ai/ContentPartBuilder.cpp
                                      ai/ToolCalling.cpp)
else()
  add_library(CortexKernelCore STATIC kernel/CortexKernelImpl.cpp
                                      ai/Base64.cpp
                                      ai/ContentPartBuilder.cpp
                                      ai/ToolCalling.cpp)
endif()

set_target_properties(
  CortexKernelCore PROPERTIES CXX_STANDARD ${CK_CXX_STANDARD}
                              GLUECODIUM_VERSION "${CK_GLUECODIUM_VERSION}")

if(ANDROID)
  set_target_properties(
    CortexKernelCore PROPERTIES OUTPUT_NAME CortexKernelCore
                                GLUECODIUM_KOTLIN_PACKAGE "com.cortexswarm")
endif()

# Full generation: Gluecodium COMMON + Kernel Lime. CortexKernelMemory /
# AILiteRT use MAIN_ONLY and link this target.
gluecodium_generate(CortexKernelCore GENERATORS ${_gluecodium_generators})

gluecodium_target_lime_sources(
  CortexKernelCore
  PUBLIC
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/core/Kernel.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/memory/MemoryStore.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/ai/StreamingCallback.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/ai/AiConnector.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/ai/ChatCompletionConnector.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/ai/TextGenerationConnector.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/ai/EmbeddingGenerationConnector.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/ai/ContentPartBuilder.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/ai/ToolCalling.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/MetadataKeys.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/MetadataValues.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/JsonKeys.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ErrorMessages.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ModelInfo.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ExecutionSettings.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/InferenceResult.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/FinishReason.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/StreamingChunk.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ChatMessage.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ContentPart.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/TokenUsage.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ToolChoice.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ToolDefinition.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ToolResult.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/StreamingCapability.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ConstrainedDecoding.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ToolCall.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ToolCallTokens.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ThinkingTokens.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/AiSettings.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/memory/MemoryRecord.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/runtime/RuntimeTypes.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/runtime/InferenceSession.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/runtime/RuntimeDiagnostics.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/runtime/InferenceRuntime.lime")

target_include_directories(
  CortexKernelCore
  PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}>
  PRIVATE $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/..>
)

target_compile_options(
  CortexKernelCore PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")

# Link-only: RuntimeFacade.cpp (compiled in CortexKernelAiRuntime) implements
# the Gluecodium InferenceRuntime bridge symbols. Core SHARED absorbs them at
# link time. iOS Xcode: force-load the static archive without target_link_libraries
# (avoids SHARED↔STATIC CMake cycle with Runtime→Core).
# Mobile: Runtime is OBJECT and linked into Core.framework / libCortexKernelCore.so.
# Desktop: static Runtime archive linked privately into Core.
target_link_libraries(CortexKernelCore PRIVATE CortexKernelAiRuntime)
