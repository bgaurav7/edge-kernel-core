if(ANDROID)
  add_library(CortexKernelCore SHARED kernel/CortexKernelImpl.cpp)
  target_link_options(CortexKernelCore PRIVATE "LINKER:-z,max-page-size=16384")
elseif(CMAKE_GENERATOR STREQUAL "Xcode")
  add_library(CortexKernelCore SHARED kernel/CortexKernelImpl.cpp)
else()
  add_library(CortexKernelCore STATIC kernel/CortexKernelImpl.cpp)
endif()

set_target_properties(
  CortexKernelCore
  PROPERTIES CXX_STANDARD ${CK_CXX_STANDARD}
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
  CortexKernelCore PUBLIC
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/core/kernel/Kernel.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/core/ai/AiConnector.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/core/ai/ChatCompletionConnector.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/core/ai/TextGenerationConnector.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/core/ai/EmbeddingConnector.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/core/ai/StreamingListener.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ChatMessage.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ChatRole.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ContentPart.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ContentPartType.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ExecutionSettings.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/InferenceResult.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/FinishReason.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ModelInfo.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/StreamChunk.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/TokenUsage.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ToolCall.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ToolCallChunk.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ToolChoice.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ToolDefinition.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ToolParameter.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ToolParameterType.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ToolResult.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ImageDetail.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/StreamingCapability.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/ai/ConstrainedDecoding.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/core/memory/MemoryStore.lime"
  "${CMAKE_CURRENT_LIST_DIR}/../../idl/types/memory/MemoryRecord.lime")

target_compile_options(
  CortexKernelCore PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/permissive->")
