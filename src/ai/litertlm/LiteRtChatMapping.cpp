#include "LiteRtChatMapping.h"

#ifdef CK_WITH_LITERTLM

#include "LiteRtUtils.h"

#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/FinishReason.h>
#include <com/cortexswarm/cortexkernel/core/ToolCall.h>
#include <com/cortexswarm/cortexkernel/core/ToolDefinition.h>
#include <com/cortexswarm/cortexkernel/core/ToolParameter.h>
#include <com/cortexswarm/cortexkernel/core/ToolParameterType.h>
#include <com/cortexswarm/cortexkernel/core/ToolResult.h>

#include <nlohmann/json.hpp>

namespace cortexkernel::litertlm {

namespace {

using com::cortexswarm::cortexkernel::core::ChatMessage;
using com::cortexswarm::cortexkernel::core::ChatRole;
using com::cortexswarm::cortexkernel::core::ContentPart;
using com::cortexswarm::cortexkernel::core::ContentPartType;
using com::cortexswarm::cortexkernel::core::ExecutionSettings;
using com::cortexswarm::cortexkernel::core::FinishReason;
using com::cortexswarm::cortexkernel::core::InferenceResult;
using com::cortexswarm::cortexkernel::core::ToolCall;
using com::cortexswarm::cortexkernel::core::ToolDefinition;
using com::cortexswarm::cortexkernel::core::ToolParameter;
using com::cortexswarm::cortexkernel::core::ToolParameterType;
using com::cortexswarm::cortexkernel::core::ToolResult;

using ::litert::lm::Message;

nlohmann::ordered_json ToToolsJson(const std::vector<ToolDefinition>& Tools) {
  if (Tools.empty()) {
    return nlohmann::ordered_json::array();
  }
  nlohmann::ordered_json Arr = nlohmann::ordered_json::array();
  for (const auto& Tool : Tools) {
    nlohmann::ordered_json Props = nlohmann::ordered_json::object();
    nlohmann::ordered_json Required = nlohmann::ordered_json::array();
    for (const auto& Param : Tool.parameters) {
      std::string TypeStr;
      switch (Param.type) {
        case ToolParameterType::STRING:
          TypeStr = "string";
          break;
        case ToolParameterType::INTEGER:
          TypeStr = "integer";
          break;
        case ToolParameterType::FLOAT:
          TypeStr = "number";
          break;
        case ToolParameterType::BOOLEAN:
          TypeStr = "boolean";
          break;
        case ToolParameterType::OBJECT:
          TypeStr = "object";
          break;
        case ToolParameterType::ARRAY:
          TypeStr = "array";
          break;
      }
      nlohmann::ordered_json Prop = {{"type", TypeStr}, {"description", Param.description}};
      if (!Param.enum_values.empty()) {
        Prop["enum"] = Param.enum_values;
      }
      Props[Param.name] = std::move(Prop);
      if (Param.required) {
        Required.push_back(Param.name);
      }
    }
    Arr.push_back(nlohmann::ordered_json{
        {"name", Tool.name},
        {"description", Tool.description},
        {"parameters",
         nlohmann::ordered_json{{"type", "object"},
                                {"properties", Props},
                                {"required", Required}}}});
  }
  return Arr;
}

std::vector<ToolCall> ExtractToolCalls(const Message& Json) {
  std::vector<ToolCall> Calls;
  if (!Json.contains("tool_calls")) {
    return Calls;
  }
  int Index = 0;
  for (const auto& Tc : Json["tool_calls"]) {
    ToolCall Call;
    Call.id = Tc.value("id", std::to_string(Index));
    Call.name = Tc.value("name", "");
    if (Tc.contains("arguments")) {
      const auto& Args = Tc["arguments"];
      if (Args.is_object()) {
        for (auto It = Args.begin(); It != Args.end(); ++It) {
          const auto& Value = It.value();
          Call.arguments[It.key()] =
              Value.is_string() ? Value.get<std::string>() : Value.dump();
        }
      } else if (Args.is_string()) {
        try {
          auto Parsed = nlohmann::ordered_json::parse(Args.get<std::string>());
          for (auto It = Parsed.begin(); It != Parsed.end(); ++It) {
            const auto& Value = It.value();
            Call.arguments[It.key()] =
                Value.is_string() ? Value.get<std::string>() : Value.dump();
          }
        } catch (...) {
          Call.arguments["_raw"] = Args.get<std::string>();
        }
      }
    }
    Calls.push_back(std::move(Call));
    ++Index;
  }
  return Calls;
}

}  // namespace

::litert::lm::Preface BuildLiteRtPreface(const std::vector<ChatMessage>& History,
                                        const ExecutionSettings& Settings) {
  std::string SystemText;
  for (const auto& Msg : History) {
    if (Msg.role == ChatRole::SYSTEM) {
      for (const auto& Part : Msg.parts) {
        if (Part.type == ContentPartType::TEXT && Part.text.has_value()) {
          SystemText += *Part.text;
        }
      }
      break;
    }
  }

  nlohmann::ordered_json Messages = nlohmann::ordered_json::array();
  if (!SystemText.empty()) {
    Messages.push_back(
        nlohmann::ordered_json{{"role", "system"}, {"content", SystemText}});
  }

  ::litert::lm::JsonPreface Jp;
  Jp.messages = std::move(Messages);
  Jp.tools = ToToolsJson(Settings.tools);
  Jp.extra_context = nlohmann::ordered_json::object();
  return Jp;
}

Message ToLiteRtMessage(const ChatMessage& Msg) {
  std::string Role;
  switch (Msg.role) {
    case ChatRole::USER:
      Role = "user";
      break;
    case ChatRole::ASSISTANT:
      Role = "model";
      break;
    case ChatRole::TOOL:
      Role = "tool";
      break;
    case ChatRole::SYSTEM:
      Role = "system";
      break;
  }

  if (Msg.role == ChatRole::TOOL && !Msg.tool_results.empty()) {
    std::string Content;
    for (const ToolResult& Tr : Msg.tool_results) {
      Content += Tr.name + ": " + Tr.result + "\n";
    }
    return Message{{"role", Role}, {"content", Content}};
  }

  bool AllText = true;
  for (const auto& Part : Msg.parts) {
    if (Part.type != ContentPartType::TEXT) {
      AllText = false;
      break;
    }
  }
  if (AllText) {
    std::string Text;
    for (const auto& Part : Msg.parts) {
      if (Part.text.has_value()) {
        Text += *Part.text;
      }
    }
    return Message{{"role", Role}, {"content", Text}};
  }

  nlohmann::ordered_json ContentArray = nlohmann::ordered_json::array();
  for (const ContentPart& Part : Msg.parts) {
    switch (Part.type) {
      case ContentPartType::TEXT:
        if (Part.text.has_value() && !Part.text->empty()) {
          ContentArray.push_back(
              nlohmann::ordered_json{{"type", "text"}, {"text", *Part.text}});
        }
        break;
      case ContentPartType::IMAGE:
        if (Part.image_bytes.has_value()) {
          std::vector<uint8_t> Bytes;
          Bytes.reserve(Part.image_bytes->size());
          for (int8_t Byte : *Part.image_bytes) {
            Bytes.push_back(static_cast<uint8_t>(Byte));
          }
          ContentArray.push_back(nlohmann::ordered_json{
              {"type", "image"}, {"blob", base64Encode(Bytes)}});
        } else if (Part.image_url.has_value()) {
          ContentArray.push_back(nlohmann::ordered_json{
              {"type", "image"}, {"path", urlToPath(*Part.image_url)}});
        }
        break;
      case ContentPartType::BINARY:
        if (Part.binary_mime_type.has_value() &&
            Part.binary_mime_type->find("audio") != std::string::npos) {
          if (Part.binary_bytes.has_value()) {
            std::vector<uint8_t> Bytes;
            Bytes.reserve(Part.binary_bytes->size());
            for (int8_t Byte : *Part.binary_bytes) {
              Bytes.push_back(static_cast<uint8_t>(Byte));
            }
            ContentArray.push_back(nlohmann::ordered_json{
                {"type", "audio"}, {"blob", base64Encode(Bytes)}});
          }
        }
        break;
    }
  }
  return Message{{"role", Role}, {"content", ContentArray}};
}

InferenceResult MessageToInferenceResult(const Message& Json) {
  InferenceResult Result;
  Result.tool_calls = {};
  if (Json.contains("tool_calls") && !Json["tool_calls"].is_null()) {
    Result.finish_reason = FinishReason::TOOL_CALL;
    Result.text = "";
    Result.tool_calls = ExtractToolCalls(Json);
    return Result;
  }
  if (Json.contains("content")) {
    const auto& Content = Json["content"];
    if (Content.is_string()) {
      Result.text = Content.get<std::string>();
    } else if (Content.is_array()) {
      for (const auto& Part : Content) {
        if (Part.value("type", "") == "text") {
          Result.text += Part.value("text", "");
        }
      }
    }
  }
  Result.finish_reason = FinishReason::STOP;
  return Result;
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
