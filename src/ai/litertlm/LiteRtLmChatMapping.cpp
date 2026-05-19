#include "LiteRtLmChatMapping.h"

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmMultimodalMapping.h"
#include "LiteRtLmUtils.h"

#include <cortexkernel/core/ChatRole.h>
#include <cortexkernel/core/ContentPart.h>
#include <cortexkernel/core/ContentPartType.h>
#include <cortexkernel/core/FinishReason.h>
#include <cortexkernel/core/ToolCall.h>
#include <cortexkernel/core/ToolDefinition.h>
#include <cortexkernel/core/ToolParameter.h>
#include <cortexkernel/core/ToolParameterType.h>
#include <cortexkernel/core/ToolResult.h>

#include <nlohmann/json.hpp>

namespace cortexkernel::litertlm {

namespace {

using cortexkernel::core::ChatMessage;
using cortexkernel::core::ChatRole;
using cortexkernel::core::ContentPart;
using cortexkernel::core::ContentPartType;
using cortexkernel::core::ExecutionSettings;
using cortexkernel::core::FinishReason;
using cortexkernel::core::InferenceResult;
using cortexkernel::core::ToolCall;
using cortexkernel::core::ToolChoice;
using cortexkernel::core::ToolChoiceMode;
using cortexkernel::core::ToolDefinition;
using cortexkernel::core::ToolParameter;
using cortexkernel::core::ToolParameterType;
using cortexkernel::core::ToolResult;

using ::litert::lm::Message;

// Replace invalid UTF-8 byte sequences with the Unicode replacement character
// U+FFFD (0xEF 0xBF 0xBD). nlohmann::json throws type_error.316 at
// serialization time on any non-UTF-8 byte, so sanitize text parts first.
static std::string sanitizeUtf8(const std::string& input) {
  static const char kRepl[] = "\xEF\xBF\xBD";  // U+FFFD
  std::string out;
  out.reserve(input.size());
  const auto* p   = reinterpret_cast<const unsigned char*>(input.data());
  const auto* end = p + input.size();
  while (p < end) {
    unsigned char b = *p;
    int seqLen = 0;
    uint32_t cp = 0;
    if (b < 0x80) {
      out.push_back(static_cast<char>(b));
      ++p;
      continue;
    } else if (b < 0xC2) {
      // Continuation byte or overlong 2-byte lead (0xC0/0xC1) — invalid start
      out.append(kRepl);
      ++p;
      continue;
    } else if (b < 0xE0) {
      seqLen = 2; cp = b & 0x1F;
    } else if (b < 0xF0) {
      seqLen = 3; cp = b & 0x0F;
    } else if (b < 0xF5) {
      seqLen = 4; cp = b & 0x07;
    } else {
      out.append(kRepl); ++p; continue;
    }
    if (p + seqLen > end) { out.append(kRepl); ++p; continue; }
    bool valid = true;
    for (int i = 1; i < seqLen; ++i) {
      unsigned char cb = p[i];
      if ((cb & 0xC0) != 0x80) { valid = false; break; }
      cp = (cp << 6) | (cb & 0x3F);
    }
    if (!valid) { out.append(kRepl); ++p; continue; }
    // Reject overlong encodings and surrogate halves
    if ((seqLen == 2 && cp < 0x80)   ||
        (seqLen == 3 && cp < 0x800)  ||
        (seqLen == 4 && cp < 0x10000)||
        (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) {
      out.append(kRepl); ++p; continue;
    }
    for (int i = 0; i < seqLen; ++i) out.push_back(static_cast<char>(p[i]));
    p += seqLen;
  }
  return out;
}

// Gemma models encode quote characters in tool-call JSON as the special token
// <|"|>.  Strip all occurrences so callers receive plain string values.
std::string StripSpecialTokens(std::string_view S) {
  constexpr std::string_view kGemmaQuote = "<|\"|>";
  std::string Out;
  Out.reserve(S.size());
  std::size_t Start = 0;
  std::size_t Pos;
  while ((Pos = S.find(kGemmaQuote, Start)) != std::string_view::npos) {
    Out.append(S.data() + Start, Pos - Start);
    Start = Pos + kGemmaQuote.size();
  }
  Out.append(S.data() + Start, S.size() - Start);
  return Out;
}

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
        default:
          TypeStr = "string";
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
    nlohmann::ordered_json FnDef{
        {"name", Tool.name},
        {"description", Tool.description},
        {"parameters",
         nlohmann::ordered_json{{"type", "object"},
                                {"properties", Props},
                                {"required", Required}}}};
    Arr.push_back(nlohmann::ordered_json{{"type", "function"}, {"function", std::move(FnDef)}});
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
    // ParseTextAndToolCalls wraps each entry: {"type":"function","function":{name,arguments}}
    const auto& Fn = Tc.contains("function") ? Tc["function"] : Tc;
    Call.name = Fn.value("name", "");
    Call.id = Tc.value("id", "call_" + Call.name + "_" + std::to_string(Index));
    const nlohmann::ordered_json* ArgsNode =
        Fn.contains("arguments") ? &Fn["arguments"] : nullptr;
    if (ArgsNode != nullptr && ArgsNode->is_object()) {
      for (auto It = ArgsNode->begin(); It != ArgsNode->end(); ++It) {
        const auto& Value = It.value();
        Call.arguments[It.key()] = Value.is_string()
            ? StripSpecialTokens(Value.get<std::string>())
            : Value.dump();
      }
    } else if (ArgsNode != nullptr && ArgsNode->is_string()) {
      try {
        auto Parsed = nlohmann::ordered_json::parse(
            StripSpecialTokens(ArgsNode->get<std::string>()));
        for (auto It = Parsed.begin(); It != Parsed.end(); ++It) {
          const auto& Value = It.value();
          Call.arguments[It.key()] = Value.is_string()
              ? StripSpecialTokens(Value.get<std::string>())
              : Value.dump();
        }
      } catch (const std::exception&) {
        Call.arguments["_raw"] = StripSpecialTokens(ArgsNode->get<std::string>());
      }
    }
    Calls.push_back(std::move(Call));
    ++Index;
  }
  return Calls;
}

}  // namespace

::litert::lm::Preface BuildLiteRtLmPreface(const std::vector<ChatMessage>& History,
                                        const ExecutionSettings& Settings,
                                        std::size_t prefaceCount) {
  nlohmann::ordered_json Messages = nlohmann::ordered_json::array();
  const std::size_t Limit = std::min(prefaceCount, History.size());
  for (std::size_t I = 0; I < Limit; ++I) {
    Messages.push_back(ToLiteRtLmMessage(History[I]));
  }

  const bool suppressTools =
      Settings.tool_choice.has_value() &&
      Settings.tool_choice->mode == ToolChoiceMode::NONE;

  ::litert::lm::JsonPreface Jp;
  Jp.messages = std::move(Messages);
  // When ToolChoiceMode::NONE, pass an empty tool list so the Jinja template
  // sees a valid (empty) array and cannot call any tool.
  Jp.tools = suppressTools ? nlohmann::ordered_json::array() : ToToolsJson(Settings.tools);
  nlohmann::ordered_json ExtraCtx = nlohmann::ordered_json::object();
  if (Settings.tool_choice.has_value()) {
    switch (Settings.tool_choice->mode) {
      case ToolChoiceMode::NONE:
        break;
      case ToolChoiceMode::REQUIRED:
        ExtraCtx["tool_choice"] = "required";
        if (Settings.tool_choice->forced_tool_name.has_value()) {
          ExtraCtx["tool_choice_function"] = *Settings.tool_choice->forced_tool_name;
        }
        break;
      case ToolChoiceMode::AUTO:
        ExtraCtx["tool_choice"] = "auto";
        break;
      default:
        ExtraCtx["tool_choice"] = "auto";
        break;
    }
  }
  Jp.extra_context = std::move(ExtraCtx);
  return Jp;
}

Message ToLiteRtLmMessage(const ChatMessage& Msg) {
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

  // ASSISTANT with recorded tool calls → re-emit tool_calls so the preface is correct
  if (Msg.role == ChatRole::ASSISTANT) {
    auto It = Msg.metadata.find("_tool_calls_json");
    if (It == Msg.metadata.end()) {
      It = Msg.metadata.find("__tool_calls");
    }
    if (It != Msg.metadata.end() && !It->second.empty()) {
      try {
        auto ToolCallsJson = nlohmann::ordered_json::parse(It->second);
        std::string Text;
        for (const auto& Part : Msg.parts) {
          if (Part.type == ContentPartType::TEXT && Part.text.has_value()) {
            Text += *Part.text;
          }
        }
        // If there's NO text but we have multimodal stripping metadata,
        // we MUST use an array content even for tool calls to avoid ambiguity.
        bool hasStripping = Msg.metadata.count("strippedVisionTurns") || Msg.metadata.count("strippedAudioTurns");
        if (Text.empty() && hasStripping) {
             return Message{{"role", Role}, {"content", nlohmann::ordered_json::array()}, {"tool_calls", ToolCallsJson}};
        }
        return Message{{"role", Role}, {"content", Text}, {"tool_calls", ToolCallsJson}};
      } catch (const std::exception&) {}
    }
  }

  if (Msg.role == ChatRole::TOOL && !Msg.tool_results.empty()) {
    // Gemma4 Jinja template checks `message['content'] is sequence` (minijinja
    // treats JSON arrays as sequences, JSON objects as mappings — not sequences).
    // Always use an array so the template's tool-response branch is reached.
    // "response" must be an object (template calls .items() on it).
    auto MakeResponseEntry = [](const ToolResult& Tr) -> nlohmann::ordered_json {
      nlohmann::ordered_json ResponseJson;
      try {
        ResponseJson = nlohmann::ordered_json::parse(Tr.result);
      } catch (...) {
        ResponseJson = Tr.result;
      }
      if (!ResponseJson.is_object()) {
        ResponseJson = nlohmann::ordered_json{{"result", std::move(ResponseJson)}};
      }
      if (Tr.is_error) {
        ResponseJson["is_error"] = true;
      }
      return nlohmann::ordered_json{{"type", "tool_response"}, {"name", Tr.name}, {"response", std::move(ResponseJson)}};
    };

    nlohmann::ordered_json ContentArray = nlohmann::ordered_json::array();
    for (const ToolResult& Tr : Msg.tool_results) {
      ContentArray.push_back(MakeResponseEntry(Tr));
    }
    return Message{{"role", Role}, {"content", std::move(ContentArray)}};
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
              nlohmann::ordered_json{{"type", "text"}, {"text", sanitizeUtf8(*Part.text)}});
        }
        break;
      case ContentPartType::IMAGE: {
        auto ImageJson = LiteRtLmMultimodalMapping::toImagePart(Part);
        if (ImageJson.has_value()) {
          ContentArray.push_back(*ImageJson);
        }
        break;
      }
      case ContentPartType::AUDIO: {
        auto AudioJson = LiteRtLmMultimodalMapping::toAudioPart(Part);
        if (AudioJson.has_value()) {
          ContentArray.push_back(*AudioJson);
        }
        break;
      }
      case ContentPartType::BINARY:
        break;
    }
  }
  return Message{{"role", Role}, {"content", ContentArray}};
}

std::string extractTextContent(const Message& content) {
  if (content.is_string()) return content.get<std::string>();
  if (content.is_array()) {
    std::string result;
    for (const auto& part : content) {
      if (part.value("type", "") == "text") {
        result += part.value("text", "");
      }
    }
    return result;
  }
  return {};
}

InferenceResult MessageToInferenceResult(const Message& Json) {
  InferenceResult Result;
  Result.tool_calls = {};
  if (Json.contains("tool_calls") && !Json["tool_calls"].is_null() &&
      !Json["tool_calls"].empty()) {
    Result.finish_reason = FinishReason::TOOL_CALL;
    Result.text = "";
    Result.tool_calls = ExtractToolCalls(Json);
    Result.metadata["_tool_calls_json"] = StripSpecialTokens(Json["tool_calls"].dump());
    return Result;
  }
  if (Json.contains("content")) {
    Result.text = extractTextContent(Json["content"]);
  }
  // Extract thinking content from the channel set up by recreateConversation.
  // Present when thinking mode was enabled and the model emitted <think> tokens;
  // the LiteRT-LM channel mechanism moved them out of "content" into this field.
  if (Json.contains("channels")) {
    const auto& channels = Json["channels"];
    if (channels.is_object() && channels.contains("thought") &&
        channels["thought"].is_string()) {
      const std::string thinking = channels["thought"].get<std::string>();
      if (!thinking.empty()) {
        Result.metadata["thinking"] = thinking;
      }
    }
  }
  Result.finish_reason = Result.text.empty() ? FinishReason::OTHER : FinishReason::STOP;
  return Result;
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
