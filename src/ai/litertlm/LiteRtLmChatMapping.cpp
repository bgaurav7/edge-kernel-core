#include "LiteRtLmChatMapping.h"

#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ContentPart.h>
#include <cortexkernel/core/ai/FinishReason.h>
#include <cortexkernel/core/ai/InferenceResult.h>
#include <cortexkernel/core/ai/JsonKeys.h>
#include "LiteRtLmWire.h"
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/StreamingChunk.h>
#include <cortexkernel/core/ai/ToolCall.h>
#include <cortexkernel/core/ai/ToolDefinition.h>
#include <cortexkernel/core/ai/ToolParameter.h>
#include <cortexkernel/core/ai/ToolParameterType.h>
#include <cortexkernel/core/ai/ToolResult.h>

#include <nlohmann/json.hpp>

#include "LiteRtLmMultimodalMapping.h"
#include "LiteRtLmUtils.h"

#ifdef CK_WITH_LITERTLM
#include "runtime/conversation/io_types.h"
#endif

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
#ifdef CK_WITH_LITERTLM

namespace {

using ai::ChatMessage;
using ai::ChatRole;
using ai::ContentPart;
using ai::ContentPartType;
using ai::FinishReason;
using ai::InferenceResult;
using ai::JsonKeys;
using ai::MetadataKeys;
using ai::StreamingChunk;
using ai::ToolCall;
using ai::ToolDefinition;
using ai::ToolParameter;
using ai::ToolParameterType;
using ai::ToolResult;

std::string extractTextContentInternal(const nlohmann::ordered_json& Content) {
  if (Content.is_string()) {
    return Content.get<std::string>();
  }
  if (Content.is_array()) {
    std::string Text;
    for (const auto& Part : Content) {
      if (Part.is_object() && Part.contains(JsonKeys::TEXT) &&
          Part[JsonKeys::TEXT].is_string()) {
        Text += Part[JsonKeys::TEXT].get<std::string>();
      }
    }
    return Text;
  }
  return {};
}

// Replace invalid UTF-8 with U+FFFD so nlohmann::json does not throw at serialize.
static std::string sanitizeUtf8(const std::string& input) {
  static const char kRepl[] = "\xEF\xBF\xBD";
  std::string out;
  out.reserve(input.size());
  const auto* p = reinterpret_cast<const unsigned char*>(input.data());
  const auto* end = p + input.size();
  while (p < end) {
    const unsigned char b = *p;
    int seq_len = 0;
    uint32_t cp = 0;
    if (b < 0x80) {
      out.push_back(static_cast<char>(b));
      ++p;
      continue;
    }
    if (b < 0xC2) {
      out.append(kRepl);
      ++p;
      continue;
    }
    if (b < 0xE0) {
      seq_len = 2;
      cp = b & 0x1F;
    } else if (b < 0xF0) {
      seq_len = 3;
      cp = b & 0x0F;
    } else if (b < 0xF5) {
      seq_len = 4;
      cp = b & 0x07;
    } else {
      out.append(kRepl);
      ++p;
      continue;
    }
    if (p + seq_len > end) {
      out.append(kRepl);
      ++p;
      continue;
    }
    bool valid = true;
    for (int i = 1; i < seq_len; ++i) {
      const unsigned char cb = p[i];
      if ((cb & 0xC0) != 0x80) {
        valid = false;
        break;
      }
      cp = (cp << 6) | (cb & 0x3F);
    }
    if (!valid) {
      out.append(kRepl);
      ++p;
      continue;
    }
    if ((seq_len == 2 && cp < 0x80) || (seq_len == 3 && cp < 0x800) ||
        (seq_len == 4 && cp < 0x10000) || (cp >= 0xD800 && cp <= 0xDFFF) ||
        cp > 0x10FFFF) {
      out.append(kRepl);
      ++p;
      continue;
    }
    for (int i = 0; i < seq_len; ++i) {
      out.push_back(static_cast<char>(p[i]));
    }
    p += seq_len;
  }
  return out;
}

static std::string textForJson(const std::optional<std::string>& text) {
  return sanitizeUtf8(text.value_or(""));
}

static std::string textForJson(const std::string& text) {
  return sanitizeUtf8(text);
}

static const std::string kGemmaQuoteToken = "<|\"|>";

static void stripGemmaQuoteTokens(std::string& text) {
  size_t pos;
  while ((pos = text.find(kGemmaQuoteToken)) != std::string::npos) {
    text.erase(pos, kGemmaQuoteToken.length());
  }
}

static std::string buildWireJsonFromToolCalls(
    const std::vector<ToolCall>& toolCalls) {
  nlohmann::ordered_json root;
  root[JsonKeys::ROLE] = kWireRoleModel;
  root[JsonKeys::CONTENT] = "";
  nlohmann::ordered_json arr = nlohmann::ordered_json::array();
  for (const auto& tc : toolCalls) {
    nlohmann::ordered_json args = nlohmann::ordered_json::object();
    for (const auto& kv : tc.arguments) {
      args[kv.first] = kv.second;
    }
    nlohmann::ordered_json fn;
    fn[JsonKeys::NAME] = tc.name;
    fn[JsonKeys::ARGUMENTS] = std::move(args);
    nlohmann::ordered_json entry;
    entry[JsonKeys::ID] = tc.id;
    entry[JsonKeys::TYPE] = JsonKeys::TYPE_VALUE_FUNCTION;
    entry[JsonKeys::FUNCTION] = std::move(fn);
    arr.push_back(std::move(entry));
  }
  root[JsonKeys::TOOL_CALLS] = std::move(arr);
  return root.dump();
}

static const char* toolParameterTypeJson(ToolParameterType type) {
  switch (type) {
    case ToolParameterType::STRING:
      return "string";
    case ToolParameterType::INTEGER:
      return "integer";
    case ToolParameterType::FLOAT:
      return "number";
    case ToolParameterType::BOOLEAN:
      return "boolean";
    case ToolParameterType::OBJECT:
      return "object";
    case ToolParameterType::ARRAY:
      return "array";
    default:
      return "string";
  }
}

nlohmann::ordered_json ToToolsJson(const std::vector<ToolDefinition>& tools) {
  if (tools.empty()) {
    return nlohmann::ordered_json::array();
  }
  nlohmann::ordered_json arr = nlohmann::ordered_json::array();
  for (const auto& tool : tools) {
    nlohmann::ordered_json props = nlohmann::ordered_json::object();
    nlohmann::ordered_json required = nlohmann::ordered_json::array();
    for (const auto& param : tool.parameters) {
      const std::string param_name = textForJson(param.name);
      nlohmann::ordered_json prop = {
          {JsonKeys::TYPE, toolParameterTypeJson(param.type)},
          {"description", textForJson(param.description)}};
      if (!param.enum_values.empty()) {
        nlohmann::ordered_json enum_arr = nlohmann::ordered_json::array();
        for (const auto& value : param.enum_values) {
          enum_arr.push_back(textForJson(value));
        }
        prop["enum"] = std::move(enum_arr);
      }
      props[param_name] = std::move(prop);
      if (param.required) {
        required.push_back(param_name);
      }
    }
    nlohmann::ordered_json fn_def{
        {JsonKeys::NAME, textForJson(tool.name)},
        {"description", textForJson(tool.description)},
        {JsonKeys::PARAMETERS,
         nlohmann::ordered_json{{JsonKeys::TYPE, JsonKeys::TYPE_VALUE_OBJECT},
                                {JsonKeys::PROPERTIES, props},
                                {JsonKeys::REQUIRED, required}}}};
    arr.push_back(nlohmann::ordered_json{
        {JsonKeys::TYPE, JsonKeys::TYPE_VALUE_FUNCTION},
        {JsonKeys::FUNCTION, std::move(fn_def)}});
  }
  return arr;
}

}  // namespace

std::vector<ai::ToolCall> extractToolCallsFromWireMessage(
    const ::litert::lm::Message& Msg) {
  using ai::JsonKeys;
  using ai::ToolCall;

  std::vector<ToolCall> ToolCalls;
  if (!Msg.contains(JsonKeys::TOOL_CALLS) ||
      !Msg[JsonKeys::TOOL_CALLS].is_array()) {
    return ToolCalls;
  }

  int index = 0;
  for (const auto& tc_json : Msg[JsonKeys::TOOL_CALLS]) {
    if (!tc_json.is_object() || !tc_json.contains(JsonKeys::FUNCTION)) continue;
    const auto& fn = tc_json[JsonKeys::FUNCTION];
    if (!fn.contains(JsonKeys::NAME) || !fn[JsonKeys::NAME].is_string())
      continue;

    ToolCall tc;
    const std::string name = fn[JsonKeys::NAME].get<std::string>();
    tc.id = tc_json.contains(JsonKeys::ID)
                ? tc_json[JsonKeys::ID].get<std::string>()
                : "call_" + name + "_" + std::to_string(index++);
    tc.name = name;

    if (fn.contains(JsonKeys::ARGUMENTS)) {
      if (fn[JsonKeys::ARGUMENTS].is_string()) {
        std::string args = fn[JsonKeys::ARGUMENTS].get<std::string>();

        static const std::string kGemmaQuote = "<|\"|>";
        size_t qpos;
        while ((qpos = args.find(kGemmaQuote)) != std::string::npos) {
          args.erase(qpos, kGemmaQuote.length());
        }

        try {
          auto args_json = nlohmann::ordered_json::parse(args);
          if (args_json.is_object()) {
            for (auto it = args_json.begin(); it != args_json.end(); ++it) {
              std::string val = it.value().is_string()
                                    ? it.value().get<std::string>()
                                    : it.value().dump();

              size_t inner_qpos;
              while ((inner_qpos = val.find(kGemmaQuote)) !=
                     std::string::npos) {
                val.erase(inner_qpos, kGemmaQuote.length());
              }
              tc.arguments[it.key()] = val;
            }
          } else {
            tc.arguments["_raw"] = args;
          }
        } catch (...) {
          tc.arguments["_raw"] = args;
        }
      } else if (fn[JsonKeys::ARGUMENTS].is_object()) {
        for (auto it = fn[JsonKeys::ARGUMENTS].begin();
             it != fn[JsonKeys::ARGUMENTS].end(); ++it) {
          std::string val = it.value().is_string()
                                ? it.value().get<std::string>()
                                : it.value().dump();
          static const std::string kGemmaQuote = "<|\"|>";
          size_t inner_qpos;
          while ((inner_qpos = val.find(kGemmaQuote)) != std::string::npos) {
            val.erase(inner_qpos, kGemmaQuote.length());
          }
          tc.arguments[it.key()] = val;
        }
      }
    }
    ToolCalls.push_back(std::move(tc));
  }
  return ToolCalls;
}

::litert::lm::Message ToLiteRtLmMessage(const ai::ChatMessage& Msg) {
  using ai::ChatRole;
  using ai::ContentPartType;
  using ai::JsonKeys;
  using ai::MetadataKeys;

  const std::string Role = wireRoleForChatRole(Msg.role);

  if (Msg.role == ChatRole::TOOL) {
    nlohmann::ordered_json ContentArr = nlohmann::ordered_json::array();
    for (const auto& Res : Msg.tool_results) {
      nlohmann::ordered_json ResJson;
      ResJson[JsonKeys::TYPE] = JsonKeys::TYPE_VALUE_TOOL_RESPONSE;
      ResJson[JsonKeys::NAME] = textForJson(Res.name);
      nlohmann::ordered_json resp;
      try {
        resp = nlohmann::ordered_json::parse(Res.result);
      } catch (...) {
        resp = nlohmann::ordered_json{
            {JsonKeys::RESULT, textForJson(Res.result)}};
      }
      if (Res.is_error) {
        if (resp.is_object())
          resp[JsonKeys::IS_ERROR] = true;
        else
          resp = nlohmann::ordered_json{{JsonKeys::RESULT, textForJson(Res.result)},
                                        {JsonKeys::IS_ERROR, true}};
      }
      ResJson[JsonKeys::RESPONSE] = resp;
      ContentArr.push_back(ResJson);
    }
    return ::litert::lm::Message{{JsonKeys::ROLE, Role},
                                 {JsonKeys::CONTENT, ContentArr}};
  }

  if (Msg.role == ChatRole::ASSISTANT) {
    if (auto wire_it = Msg.metadata.find(MetadataKeys::LITERT_WIRE_MESSAGE);
        wire_it != Msg.metadata.end() && !wire_it->second.empty()) {
      std::string wire = wire_it->second;
      stripGemmaQuoteTokens(wire);
      return ::litert::lm::Message::parse(wire);
    }
  }

  if (Msg.parts.size() == 1 && Msg.parts[0].type == ContentPartType::TEXT) {
    return ::litert::lm::Message{{JsonKeys::ROLE, Role},
                                 {JsonKeys::CONTENT, textForJson(Msg.parts[0].text)}};
  }

  bool allText = true;
  for (const auto& Part : Msg.parts) {
    if (Part.type != ContentPartType::TEXT) {
      allText = false;
      break;
    }
  }

  if (allText) {
    std::string combined;
    for (const auto& Part : Msg.parts) {
      combined += textForJson(Part.text);
    }
    return ::litert::lm::Message{{JsonKeys::ROLE, Role},
                                 {JsonKeys::CONTENT, combined}};
  }

  nlohmann::ordered_json ContentArr = nlohmann::ordered_json::array();
  for (const auto& Part : Msg.parts) {
    switch (Part.type) {
      case ContentPartType::TEXT: {
        const std::string text = textForJson(Part.text);
        if (!text.empty()) {
          ContentArr.push_back(
              {{JsonKeys::TYPE, JsonKeys::TEXT}, {JsonKeys::TEXT, text}});
        }
        break;
      }
      case ContentPartType::IMAGE: {
        if (auto item = LiteRtLmMultimodalMapping::toImagePart(Part)) {
          ContentArr.push_back(*item);
        }
        break;
      }
      case ContentPartType::AUDIO: {
        if (auto item = LiteRtLmMultimodalMapping::toAudioPart(Part)) {
          ContentArr.push_back(*item);
        }
        break;
      }
      case ContentPartType::BINARY:
        break;
    }
  }

  return ::litert::lm::Message{{JsonKeys::ROLE, Role},
                               {JsonKeys::CONTENT, ContentArr}};
}

ai::InferenceResult MessageToInferenceResultFromJson(const std::string& json) {
  return MessageToInferenceResult(::litert::lm::Message::parse(json));
}

ai::InferenceResult MessageToInferenceResult(const ::litert::lm::Message& Msg) {
  using ai::FinishReason;
  using ai::JsonKeys;
  using ai::MetadataKeys;

  ai::InferenceResult Result;
  if (Msg.contains(JsonKeys::TOOL_CALLS) &&
      !Msg[JsonKeys::TOOL_CALLS].empty()) {
    Result.tool_calls = extractToolCallsFromWireMessage(Msg);
    Result.metadata[MetadataKeys::LITERT_WIRE_MESSAGE] =
        buildWireJsonFromToolCalls(Result.tool_calls);
    Result.finish_reason = FinishReason::TOOL_CALL;
    return Result;
  }
  if (Msg.contains(JsonKeys::CONTENT)) {
    Result.text = extractTextContentInternal(Msg[JsonKeys::CONTENT]);
  }
  if (Msg.contains(JsonKeys::CHANNELS)) {
    const auto& channels = Msg[JsonKeys::CHANNELS];
    if (channels.is_object() && channels.contains(JsonKeys::THOUGHT) &&
        channels[JsonKeys::THOUGHT].is_string()) {
      const std::string thinking =
          channels[JsonKeys::THOUGHT].get<std::string>();
      if (!thinking.empty()) {
        Result.metadata[MetadataKeys::THINKING] = thinking;
      }
    }
  }
  Result.finish_reason =
      Result.text.empty() ? FinishReason::OTHER : FinishReason::STOP;
  return Result;
}

std::string extractTextContent(const ::litert::lm::Message& content) {
  if (content.contains(JsonKeys::CONTENT)) {
    return extractTextContentInternal(content[JsonKeys::CONTENT]);
  }
  return {};
}

::litert::lm::Preface BuildLiteRtLmPreface(
    const std::vector<ai::ChatMessage>& History,
    const ai::ExecutionSettings& Settings, std::size_t prefaceCount) {
  ::litert::lm::JsonPreface p;
  p.messages = nlohmann::ordered_json::array();
  p.tools = nlohmann::ordered_json::array();
  p.extra_context = nlohmann::ordered_json::object();

  for (std::size_t i = 0; i < prefaceCount && i < History.size(); ++i) {
    p.messages.push_back(ToLiteRtLmMessage(History[i]));
  }

  const bool suppress_tools =
      Settings.tool_choice.has_value() &&
      Settings.tool_choice->mode == ai::ToolChoiceMode::NONE;
  // NONE: empty tools array so Jinja cannot invoke any function.
  p.tools = suppress_tools ? nlohmann::ordered_json::array()
                           : ToToolsJson(Settings.tools);

  if (Settings.tool_choice.has_value()) {
    using ai::ToolChoiceMode;
    switch (Settings.tool_choice->mode) {
      case ToolChoiceMode::NONE:
        p.tools = nlohmann::ordered_json::array();
        break;
      case ToolChoiceMode::AUTO:
        p.extra_context[kExtraToolChoice] = kExtraToolChoiceAuto;
        break;
      case ToolChoiceMode::REQUIRED:
        if (Settings.tool_choice->forced_tool_name.has_value() &&
            !Settings.tool_choice->forced_tool_name->empty()) {
          p.extra_context[kExtraToolChoice] = kExtraToolChoiceRequired;
          p.extra_context[kExtraToolChoiceFunction] =
              *Settings.tool_choice->forced_tool_name;
        } else {
          p.extra_context[kExtraToolChoice] = kExtraToolChoiceRequired;
        }
        break;
    }
  }

  return p;
}

#endif  // CK_WITH_LITERTLM

}  // namespace cortexkernel::litertlm
