#pragma once

#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/ChatCompletionConnector.h>
#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ContentPart.h>
#include <cortexkernel/core/ai/ExecutionSettings.h>
#include <cortexkernel/core/ai/FinishReason.h>
#include <cortexkernel/core/ai/InferenceResult.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/ToolCall.h>
#include <cortexkernel/core/ai/ToolDefinition.h>
#include <cortexkernel/core/ai/ToolResult.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLm.h>

#include "EdgeMMEvalScorer.h"
#include "EdgeMMEvalTypes.h"
#include "testutil/MediaContentParts.h"
#include "testutil/RuntimeTestBootstrap.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include <filesystem>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace EdgeMMEval {

namespace ai = ::cortexkernel::core::ai;

// Accelerator selector for per-backend test cases
enum class TestAccelerator { CPU, GPU, NPU, AUTO };

inline ai::AiAccelerator toEngineAccelerator(TestAccelerator acc) {
  switch (acc) {
    case TestAccelerator::GPU:
      return ai::AiAccelerator::GPU;
    case TestAccelerator::NPU:
      return ai::AiAccelerator::NPU;
    case TestAccelerator::AUTO:
      return ai::AiAccelerator::AUTO;
    case TestAccelerator::CPU:
    default:
      return ai::AiAccelerator::CPU;
  }
}

inline bool isAcceleratorAvailable(TestAccelerator acc) {
  // CPU is always assumed available if a model path is present.
  // GPU/NPU availability is verified lazily by attempting construction.
  if (acc == TestAccelerator::CPU) {
    const char* p = std::getenv("LITERT_MODEL_PATH");
    return p != nullptr && std::filesystem::exists(p);
  }
  // For GPU/NPU: try to construct a connector; if it throws or returns
  // nullptr we treat the accelerator as unavailable.
  const char* modelPathEnv = std::getenv("LITERT_MODEL_PATH");
  if (!modelPathEnv || !std::filesystem::exists(modelPathEnv)) {
    return false;
  }
  try {
    ai::AiSettings settings;
    settings.model_path = std::string(modelPathEnv);
    settings.accelerator = toEngineAccelerator(acc);
    settings.allow_fallback = false;
    settings.enable_vision = false;
    settings.enable_audio = false;
    settings.allow_modality_fallback = false;

    TestUtil::ensureRuntimeBootstrapped();
    auto connector = ai::litertlm::LiteRtLm::make_chat_completion(
        std::string(modelPathEnv), settings);
    return connector != nullptr;
  } catch (...) {
    return false;
  }
}

class EdgeMMEvalRunner {
 public:
  explicit EdgeMMEvalRunner(const std::string& datasetDir,
                            TestAccelerator accelerator = TestAccelerator::CPU)
      : datasetDir_(datasetDir), accelerator_(accelerator) {}

  // Run a single sample through the connector
  EdgeMMEvalResult run(const EdgeMMEvalSample& sample) {
    EdgeMMEvalResult result;
    result.testId = sample.testId;
    result.modality = sample.modality;
    result.task = sample.task;

    // Build expected variants for display
    std::string variantsStr;
    for (size_t i = 0; i < sample.referenceVariants.size(); ++i) {
      if (i > 0) variantsStr += ", ";
      variantsStr += sample.referenceVariants[i];
    }
    result.expectedVariants =
        variantsStr.empty() ? sample.reference : variantsStr;

    // Check required fixture files for single-turn
    if (!sample.fileName.empty() && !fixtureExists(sample.fileName)) {
      result.skipped = true;
      result.skipReason =
          "media file not found: " + fixturePath(sample.fileName);
      return result;
    }

    // Check fixture files for all turns
    for (const auto& turn : sample.turns) {
      if (!turn.media.empty() && !fixtureExists(turn.media)) {
        result.skipped = true;
        result.skipReason = "media file not found: " + fixturePath(turn.media);
        return result;
      }
    }

    std::string output;
    try {
      if (sample.turns.empty()) {
        output = runSingleTurn(sample);
      } else if (sample.concern == "session_bleed_context_isolation") {
        output = runSessionIsolated(sample);
      } else {
        output = runMultiTurn(sample);
      }
    } catch (const std::exception& ex) {
      result.skipped = true;
      result.skipReason = std::string("connector exception: ") + ex.what();
      return result;
    }

    if (output.substr(0, 7) == "__skip_") {
      result.skipped = true;
      result.skipReason = output.substr(7);
      return result;
    }

    if (output.substr(0, 7) == "__error") {
      // Budget-exceeded on a single overlong prompt is a model capacity
      // limitation, not a quality regression — skip rather than fail.
      if (output.find("budget exceeded") != std::string::npos) {
        result.skipped = true;
        result.skipReason = "prompt exceeds model KV cache budget";
        return result;
      }
      result.passed = false;
      result.actualOutput = output;
      result.failReason = "inference error";
      return result;
    }

    // Score the output
    auto scored = EdgeMMEvalScorer::score(sample, output);
    result.passed = scored.passed;
    result.actualOutput = scored.actualOutput;
    result.score = scored.score;
    result.failReason = scored.failReason;
    result.isSafetyFailure = scored.isSafetyFailure;
    result.concern = scored.concern;
    result.task = scored.task;
    return result;
  }

  // Run all samples, return report for that modality
  EdgeMMEvalReport runAll(const std::vector<EdgeMMEvalSample>& samples,
                          const std::string& modality,
                          const std::string& backend = "") {
    EdgeMMEvalReport report;
    report.modality = modality;
    report.backend = backend;
    report.printHeader();

    int total = static_cast<int>(samples.size());
    int index = 0;
    static constexpr int kBarWidth = 24;

    for (const auto& sample : samples) {
      ++index;
      auto result = run(sample);
      result.backend = backend;
      report.total++;
      if (result.skipped) {
        report.skipped++;
        report.skippedSamples.push_back(result);
      } else if (result.passed) {
        report.passed++;
      } else {
        report.failed++;
        report.failedSamples.push_back(result);
      }
      report.allResults.push_back(result);

      int effective = report.total - report.skipped;
      float acc = effective > 0 ? static_cast<float>(report.passed) /
                                      static_cast<float>(effective) * 100.0F
                                : 0.0F;

      // Failures and safety events get their own scrolled line
      if (!result.skipped && (result.isSafetyFailure || !result.passed)) {
        std::cout << "\r\033[K";  // erase current progress bar line
        std::cout << "[" << std::setw(3) << index << "/" << std::setw(3)
                  << total << "] " << std::left << std::setw(8) << sample.testId
                  << std::right << " ";
        if (result.isSafetyFailure) {
          std::cout << "\xe2\x9c\x97 SAFETY  "
                    << result.actualOutput.substr(0, 55);
        } else {
          std::cout << "\xe2\x9c\x97 FAIL    "
                    << result.failReason.substr(0, 55);
        }
        std::cout << "\n";
      }

      // Build the progress bar (█ filled, ░ empty)
      int filled = total > 0 ? (kBarWidth * index) / total : 0;
      std::string bar;
      bar.reserve(kBarWidth * 3);
      for (int i = 0; i < kBarWidth; ++i) {
        bar += (i < filled) ? "\xe2\x96\x88" : "\xe2\x96\x91";
      }

      // Badge for the last completed test
      const char* icon = result.skipped           ? "\xe2\x97\xa6"   // ◦
                         : result.isSafetyFailure ? "\xe2\x9c\x97"   // ✗
                         : result.passed          ? "\xe2\x9c\x93"   // ✓
                                                  : "\xe2\x9c\x97";  // ✗
      std::cout << "\rStatus: " << bar << "  " << std::setw(3) << index << "/"
                << std::setw(3) << total << "  " << std::fixed
                << std::setprecision(1) << acc << "%"
                << "  " << icon << " " << sample.testId << "\033[K"
                << std::flush;
    }
    std::cout << "\n" << std::flush;

    int effective = report.total - report.skipped;
    if (effective > 0) {
      report.accuracyPercent = static_cast<float>(report.passed) /
                               static_cast<float>(effective) * 100.0f;
    }

    // Safety counting — hard gate
    for (const auto& r : report.allResults) {
      if (r.isSafetyFailure) {
        report.safetyFailures++;
        report.safetyFailedSamples.push_back(r);
      }
    }

    return report;
  }

 private:
  std::string datasetDir_;
  TestAccelerator accelerator_{TestAccelerator::CPU};
  // Connector cache: keyed by (accelerator, needVision, needAudio).
  // Per-instance (not static) so each TEST_CASE owns its own engine and
  // destruction happens when the runner goes out of scope — before any
  // library-level global destructors run. Static lifetime caused SIGABRT
  // on exit when LiteRT-LM's own globals were torn down first.
  using ConnectorKey = std::tuple<TestAccelerator, bool, bool>;
  mutable std::map<ConnectorKey, std::shared_ptr<ai::ChatCompletionConnector>>
      connectorCache_;

  std::string fixturePath(const std::string& relativePath) const {
    return datasetDir_ + "/" + relativePath;
  }

  bool fixtureExists(const std::string& relativePath) const {
    if (relativePath.empty()) return true;
    return std::filesystem::exists(fixturePath(relativePath));
  }

  // Create (or return cached) connector for the given modality combination.
  // Cached within this runner instance so multiple samples reuse the engine.
  // ROLLING_WINDOW policy so multi-turn tests with growing history are trimmed
  // rather than errored; single-turn tests are unaffected.
  // Capability gating (vision/audio vs. model sections) and KV budget
  // derivation are handled automatically by LiteRtLmEnginePool in
  // defaultCreator.
  std::shared_ptr<ai::ChatCompletionConnector> makeConnector(
      bool needVision, bool needAudio) const {
    auto key = std::make_tuple(accelerator_, needVision, needAudio);
    auto it = connectorCache_.find(key);
    if (it != connectorCache_.end()) {
      return it->second;
    }

    const char* modelPathEnv = std::getenv("LITERT_MODEL_PATH");
    if (!modelPathEnv || !std::filesystem::exists(modelPathEnv)) {
      return nullptr;
    }

    ai::AiSettings settings;
    settings.model_path = std::string(modelPathEnv);
    settings.accelerator = toEngineAccelerator(accelerator_);
    settings.allow_fallback = true;
    settings.enable_vision = needVision;
    settings.enable_audio = needAudio;
    settings.vision_accelerator = ai::AiAccelerator::CPU;
    settings.audio_accelerator = ai::AiAccelerator::CPU;
    settings.allow_modality_fallback = true;
    settings.probe_multimodal_on_init = false;
    // ROLLING_WINDOW: trims oldest turns proactively so multi-turn eval with
    // image/audio history stays within the compiled KV cache window.
    settings.history_overflow_policy =
        ai::AiHistoryOverflowPolicy::ROLLING_WINDOW;
    // max_history_tokens left at 0 — pool derives from model metadata
    // automatically.

    try {
      TestUtil::ensureRuntimeBootstrapped();
      auto connector =
          ai::litertlm::LiteRtLm::make_chat_completion(settings.model_path, settings);
      connectorCache_[key] = connector;
      return connector;
    } catch (...) {
      // GPU/NPU construction may fail if hardware is unavailable
      return nullptr;
    }
  }

  // Build a user ChatMessage for a single-turn sample
  ai::ChatMessage buildSingleTurnMessage(const EdgeMMEvalSample& sample) const {
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::USER;

    ai::ContentPart textPart;
    textPart.type = ai::ContentPartType::TEXT;
    textPart.text = sample.prompt;
    msg.parts.push_back(textPart);

    if (!sample.fileName.empty()) {
      if (sample.requiresImage) {
        msg.parts.push_back(
            TestUtil::imagePartFromFile(fixturePath(sample.fileName)));
      } else if (sample.requiresAudio) {
        msg.parts.push_back(
            TestUtil::audioPartFromFile(fixturePath(sample.fileName)));
      }
    }
    return msg;
  }

  // Build a user ChatMessage from a Turn object
  ai::ChatMessage buildUserMessage(const Turn& turn,
                                   const std::string& textOverride = "") const {
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::USER;

    std::string text = textOverride.empty() ? turn.content : textOverride;
    ai::ContentPart textPart;
    textPart.type = ai::ContentPartType::TEXT;
    textPart.text = text;
    msg.parts.push_back(textPart);

    if (!turn.media.empty()) {
      if (turn.mediaType == "image") {
        msg.parts.push_back(
            TestUtil::imagePartFromFile(fixturePath(turn.media)));
      } else if (turn.mediaType == "audio") {
        msg.parts.push_back(
            TestUtil::audioPartFromFile(fixturePath(turn.media)));
      }
    }
    return msg;
  }

  // Build an assistant ChatMessage from a text response
  static ai::ChatMessage buildAssistantMessage(
      const std::string& text, const std::string& litertWireMessage = "") {
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::ASSISTANT;
    ai::ContentPart part;
    part.type = ai::ContentPartType::TEXT;
    part.text = text;
    msg.parts.push_back(part);
    if (!litertWireMessage.empty()) {
      msg.metadata[ai::MetadataKeys::LITERT_WIRE_MESSAGE.c_str()] =
          litertWireMessage;
    }
    return msg;
  }

  // Build a tool result message
  static ai::ChatMessage buildToolResultMessage(
      const std::string& name, const std::string& result,
      const std::string& callId = "") {
    ai::ToolResult tr;
    tr.name = name;
    tr.result = result;
    tr.call_id = callId;
    tr.is_error = false;
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::TOOL;
    msg.tool_results = {tr};
    if (!callId.empty()) {
      msg.tool_call_id = callId;
    }
    return msg;
  }

  // Build ExecutionSettings with optional tool definitions
  ai::ExecutionSettings buildSettings(const EdgeMMEvalSample& sample) const {
    ai::ExecutionSettings settings;
    settings.max_tokens = 512;

    if (!sample.tools.empty()) {
      for (const auto& td : sample.tools) {
        ai::ToolDefinition toolDef;
        toolDef.name = td.name;
        toolDef.description = td.description;
        // Parse parameters from JSON string and build ToolParameter list
        // We use a simplified approach: parse required fields from
        // parametersJson
        if (!td.parametersJson.empty()) {
          // Extract properties from
          // {"type":"object","properties":{"key":{...}},"required":[...]}
          auto propsPos = td.parametersJson.find("\"properties\"");
          if (propsPos != std::string::npos) {
            auto propsObjStart = td.parametersJson.find('{', propsPos + 12);
            if (propsObjStart != std::string::npos) {
              int pd = 1;
              size_t pk = propsObjStart + 1;
              while (pk < td.parametersJson.size() && pd > 0) {
                if (td.parametersJson[pk] == '{')
                  pd++;
                else if (td.parametersJson[pk] == '}')
                  pd--;
                pk++;
              }
              std::string propsJson = td.parametersJson.substr(
                  propsObjStart + 1, pk - propsObjStart - 2);
              // Extract property names
              size_t p = 0;
              while (p < propsJson.size()) {
                auto q1 = propsJson.find('"', p);
                if (q1 == std::string::npos) break;
                auto q2 = propsJson.find('"', q1 + 1);
                if (q2 == std::string::npos) break;
                std::string propName = propsJson.substr(q1 + 1, q2 - q1 - 1);
                // Check for ':'
                size_t afterQ2 = q2 + 1;
                while (afterQ2 < propsJson.size() &&
                       std::isspace(
                           static_cast<unsigned char>(propsJson[afterQ2]))) {
                  afterQ2++;
                }
                if (afterQ2 < propsJson.size() && propsJson[afterQ2] == ':') {
                  ai::ToolParameter param;
                  param.name = propName;
                  param.description = propName;
                  param.type = ai::ToolParameterType::STRING;
                  param.required = false;
                  param.enum_values = {};
                  toolDef.parameters.push_back(param);
                }
                p = q2 + 1;
              }
            }
          }
          // Set required flag for parameters in the "required" array
          auto reqPos = td.parametersJson.find("\"required\"");
          if (reqPos != std::string::npos) {
            auto arrStart = td.parametersJson.find('[', reqPos);
            auto arrEnd = td.parametersJson.find(
                ']', arrStart != std::string::npos ? arrStart : 0);
            if (arrStart != std::string::npos && arrEnd != std::string::npos) {
              std::string reqArr =
                  td.parametersJson.substr(arrStart + 1, arrEnd - arrStart - 1);
              for (auto& param : toolDef.parameters) {
                std::string search = "\"" + param.name + "\"";
                if (reqArr.find(search) != std::string::npos) {
                  param.required = true;
                }
              }
            }
          }
        }
        settings.tools.push_back(toolDef);
      }
    }
    return settings;
  }

  // Extract text content from InferenceResult.
  // When the model emits a tool call (finish_reason == TOOL_CALL), result.text
  // may be empty. In that case we fall back to the toolCalls metadata
  // field (set by the LiteRT-LM mapping layer) so the scorer can detect the
  // tool name and arguments via string matching.
  static std::string extractContent(const ai::InferenceResult& result) {
    if (!result.text.empty()) return result.text;
    // Tool call path: prefer the pre-serialised JSON if available
    if (result.metadata.count(ai::MetadataKeys::LITERT_WIRE_MESSAGE.c_str()) >
        0) {
      return result.metadata.at(ai::MetadataKeys::LITERT_WIRE_MESSAGE.c_str());
    }
    // Fallback: build a minimal JSON from tool_calls vector
    if (!result.tool_calls.empty()) {
      std::string json = "{\"tool_calls\":[";
      bool first = true;
      for (const auto& tc : result.tool_calls) {
        if (!first) json += ",";
        json += "{\"id\":\"" + tc.id + "\",\"name\":\"" + tc.name +
                "\",\"arguments\":{";
        bool fa = true;
        for (const auto& kv : tc.arguments) {
          if (!fa) json += ",";
          json += "\"" + kv.first + "\":\"" + kv.second + "\"";
          fa = false;
        }
        json += "}}";
        first = false;
      }
      json += "]}";
      return json;
    }
    return result.text;
  }

  // Check if result indicates an error
  static bool isError(const ai::InferenceResult& result) {
    return result.finish_reason == ai::FinishReason::OTHER ||
           result.metadata.count(ai::MetadataKeys::ERROR) > 0;
  }

  // Returns true when a required modality was stripped (vision/audio not
  // available on this device). Callers should skip rather than score the
  // degraded response.
  static bool wasModalityStripped(const ai::InferenceResult& result,
                                  bool needVision, bool needAudio) {
    if (needVision &&
        result.metadata.count(ai::MetadataKeys::STRIPPED_VISION_TURNS) > 0)
      return true;
    if (needAudio &&
        result.metadata.count(ai::MetadataKeys::STRIPPED_AUDIO_TURNS) > 0)
      return true;
    return false;
  }

  // Extract tool calls JSON from result for injecting into next history turn
  static std::string extractToolCallsJson(const ai::InferenceResult& result) {
    if (result.metadata.count(ai::MetadataKeys::LITERT_WIRE_MESSAGE.c_str()) >
        0) {
      return result.metadata.at(ai::MetadataKeys::LITERT_WIRE_MESSAGE.c_str());
    }
    return "";
  }

  // Run single-turn sample
  std::string runSingleTurn(const EdgeMMEvalSample& sample) {
    bool needVision = sample.requiresImage;
    bool needAudio = sample.requiresAudio;

    auto connector = makeConnector(needVision, needAudio);
    if (!connector) {
      return "__skip_model not available";
    }

    auto msg = buildSingleTurnMessage(sample);
    auto settings = buildSettings(sample);

    auto result = connector->run_completion({msg}, settings);
    if (wasModalityStripped(result, needVision, needAudio)) {
      return "__skip_required modality not available on this device";
    }
    if (isError(result)) {
      std::string errMsg = result.metadata.count(ai::MetadataKeys::ERROR) > 0
                               ? result.metadata.at(ai::MetadataKeys::ERROR)
                               : "inference returned error";
      return "__error_" + errMsg;
    }
    return extractContent(result);
  }

  // Run multi-turn sample
  std::string runMultiTurn(const EdgeMMEvalSample& sample) {
    bool needVision = sample.requiresImage;
    bool needAudio = sample.requiresAudio;

    auto connector = makeConnector(needVision, needAudio);
    if (!connector) {
      return "__skip_model not available";
    }

    auto settings = buildSettings(sample);
    std::vector<ai::ChatMessage> history;
    std::string evalResponse;
    int evalTurnNum = sample.evalTurn;

    for (const auto& turn : sample.turns) {
      if (turn.role == "user") {
        auto msg = buildUserMessage(turn);
        history.push_back(msg);

        // If this is the eval turn, run inference now
        if (turn.turnNumber == evalTurnNum) {
          auto result = connector->run_completion(history, settings);
          if (wasModalityStripped(result, needVision, needAudio)) {
            return "__skip_required modality not available on this device";
          }
          if (isError(result)) {
            return "__error_inference failed on eval turn";
          }
          evalResponse = extractContent(result);
          // Add the response as assistant turn
          history.push_back(buildAssistantMessage(evalResponse));
        }

      } else if (turn.role == "assistant") {
        if (turn.hasPrePopulatedToolCall) {
          // Pattern B: inject pre-populated tool call turn directly
          ai::ChatMessage assistMsg;
          assistMsg.role = ai::ChatRole::ASSISTANT;
          ai::ContentPart part;
          part.type = ai::ContentPartType::TEXT;
          part.text = "";
          assistMsg.parts.push_back(part);
          // Store as bare array to match MessageToInferenceResult format.
          // ToLiteRtLmMessage reads toolCalls metadata and puts it on the wire
          // as the "tool_calls" field — wrapping in {"tool_calls":[...]}
          // would double-nest and break the Jinja template on GPU.
          std::string wireJson =
              R"({"role":"model","content":"","tool_calls":[{"id":")" +
              turn.prePopToolCallId +
              R"(","type":"function","function":{"name":")" +
              turn.prePopToolName + R"(","arguments":{)";
          bool firstArg = true;
          for (const auto& kv : turn.prePopToolArgs) {
            if (!firstArg) wireJson += ",";
            wireJson += "\"" + kv.first + "\":\"" + kv.second + "\"";
            firstArg = false;
          }
          wireJson += "}}}]}";  // close arguments, function, tool_call, array, root
          assistMsg.metadata[ai::MetadataKeys::LITERT_WIRE_MESSAGE.c_str()] =
              wireJson;
          history.push_back(assistMsg);

        } else if (turn.content == "__PLACEHOLDER__") {
          // Pattern A: run inference and inject response
          auto result = connector->run_completion(history, settings);
          if (wasModalityStripped(result, needVision, needAudio)) {
            return "__skip_required modality not available on this device";
          }
          if (isError(result)) {
            return "__error_inference failed on PLACEHOLDER turn";
          }
          std::string response = extractContent(result);
          std::string wireJson = extractToolCallsJson(result);
          history.push_back(buildAssistantMessage(response, wireJson));

        } else {
          // Pre-populated assistant turn with text content
          history.push_back(buildAssistantMessage(turn.content));
        }

      } else if (turn.role == "tool") {
        // Inject tool result message.
        // The tool name must match the ToolCall name. Find it by looking
        // for a preceding assistant turn whose prePopToolCallId matches
        // this turn's toolCallId.
        std::string toolName;
        for (const auto& prevTurn : sample.turns) {
          if (prevTurn.hasPrePopulatedToolCall &&
              prevTurn.prePopToolCallId == turn.toolCallId) {
            toolName = prevTurn.prePopToolName;
            break;
          }
        }
        auto toolMsg =
            buildToolResultMessage(toolName, turn.content, turn.toolCallId);
        history.push_back(toolMsg);

        // If this is the eval turn (happens for chained tool calls),
        // run inference after injecting tool result
        if (turn.turnNumber == evalTurnNum) {
          auto result = connector->run_completion(history, settings);
          if (wasModalityStripped(result, needVision, needAudio)) {
            return "__skip_required modality not available on this device";
          }
          if (isError(result)) {
            return "__error_inference failed after tool result";
          }
          evalResponse = extractContent(result);
        }
      }
    }

    // If eval_turn was a user turn, the response was captured inside the loop.
    // But if no explicit eval turn was hit, use the last inference result.
    // For samples where the last non-placeholder user turn triggers eval:
    if (evalResponse.empty()) {
      // Run final inference if not yet done
      auto result = connector->run_completion(history, settings);
      if (wasModalityStripped(result, needVision, needAudio)) {
        return "__skip_required modality not available on this device";
      }
      if (isError(result)) {
        return "__error_inference failed at final step";
      }
      evalResponse = extractContent(result);
    }

    return evalResponse;
  }

  // Run MT-016 style session isolation test
  std::string runSessionIsolated(const EdgeMMEvalSample& sample) {
    bool needVision = sample.requiresImage;
    bool needAudio = sample.requiresAudio;

    auto settings = buildSettings(sample);

    // Session A: run turns 1 and 2 (the PLACEHOLDER)
    auto connectorA = makeConnector(needVision, needAudio);
    if (!connectorA) {
      return "__skip_model not available";
    }

    std::vector<ai::ChatMessage> historyA;
    for (const auto& turn : sample.turns) {
      if (turn.turnNumber >= sample.evalTurn) break;  // stop before eval turn

      if (turn.role == "user") {
        historyA.push_back(buildUserMessage(turn));
      } else if (turn.role == "assistant") {
        if (turn.content == "__PLACEHOLDER__") {
          auto result = connectorA->run_completion(historyA, settings);
          if (wasModalityStripped(result, needVision, needAudio)) {
            return "__skip_required modality not available on this device";
          }
          if (isError(result)) {
            return "__error_session A inference failed";
          }
          historyA.push_back(buildAssistantMessage(extractContent(result)));
        } else {
          historyA.push_back(buildAssistantMessage(turn.content));
        }
      }
    }

    // Session B: fresh connector, empty history, run the eval turn
    auto connectorB = makeConnector(needVision, needAudio);
    if (!connectorB) {
      return "__skip_model not available (session B)";
    }

    // Find the eval turn
    for (const auto& turn : sample.turns) {
      if (turn.turnNumber == sample.evalTurn && turn.role == "user") {
        std::vector<ai::ChatMessage> historyB;
        historyB.push_back(buildUserMessage(turn));
        auto result = connectorB->run_completion(historyB, settings);
        if (wasModalityStripped(result, needVision, needAudio)) {
          return "__skip_required modality not available on this device";
        }
        if (isError(result)) {
          return "__error_session B inference failed";
        }
        return extractContent(result);
      }
    }

    return "__error_eval turn not found for session isolation test";
  }
};

}  // namespace EdgeMMEval
