#include <cortexkernel/core/ai/ToolCalling.h>
#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ContentPart.h>
#include <cortexkernel/core/ai/ContentPartType.h>
#include <cortexkernel/core/ai/MetadataKeys.h>

namespace cortexkernel::core::ai {

ChatMessage ToolCalling::assistant_message_from_tool_call(
    const InferenceResult& result) {
  ChatMessage msg;
  msg.role = ChatRole::ASSISTANT;
  ContentPart part;
  part.type = ContentPartType::TEXT;
  part.text = "";
  msg.parts = {part};

  if (result.metadata.count(MetadataKeys::LITERT_WIRE_MESSAGE) > 0) {
    msg.metadata[MetadataKeys::LITERT_WIRE_MESSAGE] =
        result.metadata.at(MetadataKeys::LITERT_WIRE_MESSAGE);
  }
  return msg;
}

ChatMessage ToolCalling::tool_result_message(const ToolResult& result) {
  ChatMessage msg;
  msg.role = ChatRole::TOOL;
  msg.tool_results = {result};
  if (!result.call_id.empty()) {
    msg.tool_call_id = result.call_id;
  }
  return msg;
}

}  // namespace cortexkernel::core::ai
