#pragma once

#include <edgekernel/core/ai/AiSettings.h>
#include <edgekernel/core/ai/ChatRole.h>

#include <string>

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;

// LiteRT-LM JSON wire roles. ChatRole::ASSISTANT maps to "model", not
// "assistant".
inline constexpr const char* kWireRoleSystem = "system";
inline constexpr const char* kWireRoleUser = "user";
inline constexpr const char* kWireRoleModel = "model";
inline constexpr const char* kWireRoleTool = "tool";

// ModelInfo.attributes[MetadataKeys::ACCELERATOR] for LiteRT connectors
// (lowercase).
inline constexpr const char* kAcceleratorCpu = "cpu";
inline constexpr const char* kAcceleratorGpu = "gpu";
inline constexpr const char* kAcceleratorNpu = "npu";
inline constexpr const char* kAcceleratorAuto = "auto";

inline const char* acceleratorWireName(ai::AiAccelerator acc) {
  switch (acc) {
    case ai::AiAccelerator::CPU:
      return kAcceleratorCpu;
    case ai::AiAccelerator::GPU:
      return kAcceleratorGpu;
    case ai::AiAccelerator::NPU:
      return kAcceleratorNpu;
    case ai::AiAccelerator::AUTO:
      return kAcceleratorAuto;
  }
  return kAcceleratorCpu;
}

// Model turn delimiters stripped in LiteRtLmResponsePostProcessor (Mode B).
inline constexpr const char* kTurnPrefixGemmaModel = "<start_of_turn>model\n";
inline constexpr const char* kTurnSuffixGemma = "<end_of_turn>";
inline constexpr const char* kTurnPrefixImStartAssistant =
    "<|im_start|>assistant\n";
inline constexpr const char* kTurnSuffixImEnd = "<|im_end|>";

// LiteRT-LM Jinja extra_context keys and values (parallel to ToolChoiceMode).
inline constexpr const char* kExtraEnableThinking = "enable_thinking";
inline constexpr const char* kExtraToolChoice = "tool_choice";
inline constexpr const char* kExtraToolChoiceFunction = "tool_choice_function";
inline constexpr const char* kExtraToolChoiceAuto = "auto";
inline constexpr const char* kExtraToolChoiceRequired = "required";

inline std::string wireRoleForChatRole(ai::ChatRole role) {
  switch (role) {
    case ai::ChatRole::SYSTEM:
      return kWireRoleSystem;
    case ai::ChatRole::USER:
      return kWireRoleUser;
    case ai::ChatRole::ASSISTANT:
      return kWireRoleModel;
    case ai::ChatRole::TOOL:
      return kWireRoleTool;
  }
  return kWireRoleUser;
}

}  // namespace edgekernel::litertlm
