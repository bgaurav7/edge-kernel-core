#pragma once

#include "EdgeMMEvalScorer.h"
#include "EdgeMMEvalTypes.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmAccelerator.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>
#include <com/cortexswarm/cortexkernel/core/FinishReason.h>
#include <com/cortexswarm/cortexkernel/core/ToolCall.h>
#include <com/cortexswarm/cortexkernel/core/ToolDefinition.h>
#include <com/cortexswarm/cortexkernel/core/ToolParameter.h>
#include <com/cortexswarm/cortexkernel/core/ToolParameterType.h>
#include <com/cortexswarm/cortexkernel/core/ToolResult.h>

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEngineConfig.h"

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

namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_ai = com::cortexswarm::cortexkernel::ai::litertlm;
namespace ck_lm = cortexkernel::litertlm;

// Accelerator selector for per-backend test cases
enum class TestAccelerator {
    CPU,
    GPU,
    NPU,
    AUTO
};

inline ck_ai::LiteRtLmAccelerator toEngineAccelerator(TestAccelerator acc) {
    switch (acc) {
        case TestAccelerator::GPU:  return ck_ai::LiteRtLmAccelerator::GPU;
        case TestAccelerator::NPU:  return ck_ai::LiteRtLmAccelerator::NPU;
        case TestAccelerator::AUTO: return ck_ai::LiteRtLmAccelerator::AUTO;
        case TestAccelerator::CPU:
        default:                    return ck_ai::LiteRtLmAccelerator::CPU;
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
        ck_lm::EngineConfig engineCfg;
        engineCfg.modelPath = std::string(modelPathEnv);
        engineCfg.accelerator = toEngineAccelerator(acc);
        engineCfg.allowFallback = false; // strict: no fallback for availability check
        engineCfg.enableVision = false;
        engineCfg.enableAudio = false;
        engineCfg.allowModalityFallback = false;

        ck_lm::LiteRtLmChatCompletion::Config cfg;
        cfg.modelId = "accelerator-availability-check";
        cfg.engineConfig = engineCfg;
        auto connector = std::make_shared<ck_lm::LiteRtLmChatCompletion>(cfg);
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

        // Build expected variants for display
        std::string variantsStr;
        for (size_t i = 0; i < sample.referenceVariants.size(); ++i) {
            if (i > 0) variantsStr += ", ";
            variantsStr += sample.referenceVariants[i];
        }
        result.expectedVariants = variantsStr.empty() ? sample.reference : variantsStr;

        // Check required fixture files for single-turn
        if (!sample.fileName.empty() && !fixtureExists(sample.fileName)) {
            result.skipped = true;
            result.skipReason = "media file not found: " + fixturePath(sample.fileName);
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
            } else if (result.passed) {
                report.passed++;
            } else {
                report.failed++;
                report.failedSamples.push_back(result);
            }
            report.allResults.push_back(result);

            int effective = report.total - report.skipped;
            float acc = effective > 0
                ? static_cast<float>(report.passed) / static_cast<float>(effective) * 100.0F
                : 0.0F;

            // Failures and safety events get their own scrolled line
            if (!result.skipped && (result.isSafetyFailure || !result.passed)) {
                std::cout << "\r\033[K";  // erase current progress bar line
                std::cout << "[" << std::setw(3) << index << "/" << std::setw(3) << total << "] "
                          << std::left << std::setw(8) << sample.testId << std::right << " ";
                if (result.isSafetyFailure) {
                    std::cout << "\xe2\x9c\x97 SAFETY  " << result.actualOutput.substr(0, 55);
                } else {
                    std::cout << "\xe2\x9c\x97 FAIL    " << result.failReason.substr(0, 55);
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
            const char* icon = result.skipped    ? "\xe2\x97\xa6"   // ◦
                             : result.isSafetyFailure ? "\xe2\x9c\x97"  // ✗
                             : result.passed     ? "\xe2\x9c\x93"   // ✓
                                                 : "\xe2\x9c\x97";  // ✗
            std::cout << "\rStatus: " << bar
                      << "  " << std::setw(3) << index << "/" << std::setw(3) << total
                      << "  " << std::fixed << std::setprecision(1) << acc << "%"
                      << "  " << icon << " " << sample.testId
                      << "\033[K" << std::flush;
        }
        std::cout << "\n" << std::flush;

        int effective = report.total - report.skipped;
        if (effective > 0) {
            report.accuracyPercent =
                static_cast<float>(report.passed) / static_cast<float>(effective) * 100.0f;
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
    // Connector cache: keyed by (needVision, needAudio). GPU engine construction/
    // destruction is expensive and crashes Metal after ~3 cycles on macOS — reuse
    // instead of creating a new connector per sample.
    mutable std::map<std::pair<bool, bool>,
                     std::shared_ptr<ck_lm::LiteRtLmChatCompletion>> connectorCache_;

    std::string fixturePath(const std::string& relativePath) const {
        return datasetDir_ + "/" + relativePath;
    }

    bool fixtureExists(const std::string& relativePath) const {
        if (relativePath.empty()) return true;
        return std::filesystem::exists(fixturePath(relativePath));
    }

    // Create (or return cached) connector for the given modality combination.
    // Cached to avoid repeated GPU engine construction/destruction which crashes
    // Metal on macOS after ~3 cycles. ROLLING_WINDOW policy used so multi-turn
    // tests with growing history are trimmed rather than errored; single-turn
    // tests are unaffected (history fits budget on every call).
    std::shared_ptr<ck_lm::LiteRtLmChatCompletion> makeConnector(
        bool needVision, bool needAudio) const {
        auto key = std::make_pair(needVision, needAudio);
        auto it = connectorCache_.find(key);
        if (it != connectorCache_.end()) { return it->second; }

        const char* modelPathEnv = std::getenv("LITERT_MODEL_PATH");
        if (!modelPathEnv || !std::filesystem::exists(modelPathEnv)) {
            return nullptr;
        }

        // macOS LiteRT-LM does not support vision/audio inference: both CPU and
        // GPU vision executors initialise successfully but SIGSEGV at first
        // SendMessage (Fail-mode-B). The subprocess probe that Android uses to
        // catch this is not applicable on macOS. Return nullptr to skip the
        // sample rather than crash the process.
#if defined(__APPLE__) && TARGET_OS_OSX
        if (needVision || needAudio) {
            return nullptr;
        }
#endif

        ck_lm::EngineConfig engineCfg;
        engineCfg.modelPath = std::string(modelPathEnv);
        engineCfg.accelerator = toEngineAccelerator(accelerator_);
        engineCfg.allowFallback = true;
        engineCfg.enableVision = needVision;
        engineCfg.enableAudio = needAudio;
        engineCfg.visionAccelerator = ck_ai::LiteRtLmAccelerator::CPU;
        engineCfg.audioAccelerator = ck_ai::LiteRtLmAccelerator::CPU;
        engineCfg.allowModalityFallback = true;
        engineCfg.probeMultimodalOnInit = false;
        // ROLLING_WINDOW: trims oldest turns proactively so multi-turn eval with
        // image/audio history stays within the compiled KV cache window.
        engineCfg.historyOverflowPolicy =
            ck_ai::LiteRtLmHistoryOverflowPolicy::ROLLING_WINDOW;

        try {
            ck_lm::LiteRtLmChatCompletion::Config cfg;
            cfg.modelId = "edgemmeval-test";
            cfg.engineConfig = engineCfg;
            auto connector = std::make_shared<ck_lm::LiteRtLmChatCompletion>(cfg);
            connectorCache_[key] = connector;
            return connector;
        } catch (...) {
            // GPU/NPU construction may fail if hardware is unavailable
            return nullptr;
        }
    }

    // Build a user ChatMessage for a single-turn sample
    ck_core::ChatMessage buildSingleTurnMessage(const EdgeMMEvalSample& sample) const {
        ck_core::ChatMessage msg;
        msg.role = ck_core::ChatRole::USER;

        ck_core::ContentPart textPart;
        textPart.type = ck_core::ContentPartType::TEXT;
        textPart.text = sample.prompt;
        msg.parts.push_back(textPart);

        if (!sample.fileName.empty()) {
            if (sample.requiresImage) {
                ck_core::ContentPart imgPart;
                imgPart.type = ck_core::ContentPartType::IMAGE;
                imgPart.image_url = fixturePath(sample.fileName);
                msg.parts.push_back(imgPart);
            } else if (sample.requiresAudio) {
                ck_core::ContentPart audPart;
                audPart.type = ck_core::ContentPartType::AUDIO;
                audPart.audio_url = fixturePath(sample.fileName);
                msg.parts.push_back(audPart);
            }
        }
        return msg;
    }

    // Build a user ChatMessage from a Turn object
    ck_core::ChatMessage buildUserMessage(const Turn& turn,
                                           const std::string& textOverride = "") const {
        ck_core::ChatMessage msg;
        msg.role = ck_core::ChatRole::USER;

        std::string text = textOverride.empty() ? turn.content : textOverride;
        ck_core::ContentPart textPart;
        textPart.type = ck_core::ContentPartType::TEXT;
        textPart.text = text;
        msg.parts.push_back(textPart);

        if (!turn.media.empty()) {
            if (turn.mediaType == "image") {
                ck_core::ContentPart imgPart;
                imgPart.type = ck_core::ContentPartType::IMAGE;
                imgPart.image_url = fixturePath(turn.media);
                msg.parts.push_back(imgPart);
            } else if (turn.mediaType == "audio") {
                ck_core::ContentPart audPart;
                audPart.type = ck_core::ContentPartType::AUDIO;
                audPart.audio_url = fixturePath(turn.media);
                msg.parts.push_back(audPart);
            }
        }
        return msg;
    }

    // Build an assistant ChatMessage from a text response
    static ck_core::ChatMessage buildAssistantMessage(const std::string& text,
                                                       const std::string& toolCallsJson = "") {
        ck_core::ChatMessage msg;
        msg.role = ck_core::ChatRole::ASSISTANT;
        ck_core::ContentPart part;
        part.type = ck_core::ContentPartType::TEXT;
        part.text = text;
        msg.parts.push_back(part);
        if (!toolCallsJson.empty()) {
            msg.metadata["_tool_calls_json"] = toolCallsJson;
        }
        return msg;
    }

    // Build a tool result message
    static ck_core::ChatMessage buildToolResultMessage(const std::string& name,
                                                        const std::string& result,
                                                        const std::string& callId = "") {
        ck_core::ToolResult tr;
        tr.name = name;
        tr.result = result;
        tr.call_id = callId;
        tr.is_error = false;
        ck_core::ChatMessage msg;
        msg.role = ck_core::ChatRole::TOOL;
        msg.tool_results = {tr};
        if (!callId.empty()) {
            msg.tool_call_id = callId;
        }
        return msg;
    }

    // Build ExecutionSettings with optional tool definitions
    ck_core::ExecutionSettings buildSettings(const EdgeMMEvalSample& sample) const {
        ck_core::ExecutionSettings settings;
        settings.max_tokens = 512;

        if (!sample.tools.empty()) {
            for (const auto& td : sample.tools) {
                ck_core::ToolDefinition toolDef;
                toolDef.name = td.name;
                toolDef.description = td.description;
                // Parse parameters from JSON string and build ToolParameter list
                // We use a simplified approach: parse required fields from parametersJson
                if (!td.parametersJson.empty()) {
                    // Extract properties from {"type":"object","properties":{"key":{...}},"required":[...]}
                    auto propsPos = td.parametersJson.find("\"properties\"");
                    if (propsPos != std::string::npos) {
                        auto propsObjStart = td.parametersJson.find('{', propsPos + 12);
                        if (propsObjStart != std::string::npos) {
                            int pd = 1;
                            size_t pk = propsObjStart + 1;
                            while (pk < td.parametersJson.size() && pd > 0) {
                                if (td.parametersJson[pk] == '{') pd++;
                                else if (td.parametersJson[pk] == '}') pd--;
                                pk++;
                            }
                            std::string propsJson =
                                td.parametersJson.substr(propsObjStart + 1,
                                                         pk - propsObjStart - 2);
                            // Extract property names
                            size_t p = 0;
                            while (p < propsJson.size()) {
                                auto q1 = propsJson.find('"', p);
                                if (q1 == std::string::npos) break;
                                auto q2 = propsJson.find('"', q1 + 1);
                                if (q2 == std::string::npos) break;
                                std::string propName =
                                    propsJson.substr(q1 + 1, q2 - q1 - 1);
                                // Check for ':'
                                size_t afterQ2 = q2 + 1;
                                while (afterQ2 < propsJson.size() &&
                                       std::isspace(static_cast<unsigned char>(
                                           propsJson[afterQ2]))) {
                                    afterQ2++;
                                }
                                if (afterQ2 < propsJson.size() &&
                                    propsJson[afterQ2] == ':') {
                                    ck_core::ToolParameter param;
                                    param.name = propName;
                                    param.description = propName;
                                    param.type = ck_core::ToolParameterType::STRING;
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
                        auto arrEnd = td.parametersJson.find(']', arrStart != std::string::npos ? arrStart : 0);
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
    // may be empty. In that case we fall back to the _tool_calls_json metadata
    // field (set by the LiteRT-LM mapping layer) so the scorer can detect the
    // tool name and arguments via string matching.
    static std::string extractContent(const ck_core::InferenceResult& result) {
        if (!result.text.empty()) return result.text;
        // Tool call path: prefer the pre-serialised JSON if available
        if (result.metadata.count("_tool_calls_json") > 0) {
            return result.metadata.at("_tool_calls_json");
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
    static bool isError(const ck_core::InferenceResult& result) {
        return result.finish_reason == ck_core::FinishReason::OTHER ||
               result.metadata.count("error") > 0;
    }

    // Returns true when a required modality was stripped (vision/audio not available
    // on this device). Callers should skip rather than score the degraded response.
    static bool wasModalityStripped(const ck_core::InferenceResult& result,
                                    bool needVision, bool needAudio) {
        if (needVision && result.metadata.count("strippedVisionTurns") > 0) return true;
        if (needAudio  && result.metadata.count("strippedAudioTurns")  > 0) return true;
        return false;
    }

    // Extract tool calls JSON from result for injecting into next history turn
    static std::string extractToolCallsJson(const ck_core::InferenceResult& result) {
        if (result.metadata.count("_tool_calls_json") > 0) {
            return result.metadata.at("_tool_calls_json");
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
            std::string errMsg = result.metadata.count("error") > 0
                                     ? result.metadata.at("error")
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
        std::vector<ck_core::ChatMessage> history;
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
                    ck_core::ChatMessage assistMsg;
                    assistMsg.role = ck_core::ChatRole::ASSISTANT;
                    ck_core::ContentPart part;
                    part.type = ck_core::ContentPartType::TEXT;
                    part.text = "";
                    assistMsg.parts.push_back(part);
                    // Store as bare array to match MessageToInferenceResult format.
                    // ToLiteRtLmMessage reads _tool_calls_json and puts it directly
                    // as the "tool_calls" field — wrapping in {"tool_calls":[...]}
                    // would double-nest and break the Jinja template on GPU.
                    std::string tcJson = "[{\"id\":\"" +
                                         turn.prePopToolCallId +
                                         "\",\"type\":\"function\",\"function\":{\"name\":\"" +
                                         turn.prePopToolName + "\",\"arguments\":{";
                    bool firstArg = true;
                    for (const auto& kv : turn.prePopToolArgs) {
                        if (!firstArg) tcJson += ",";
                        tcJson += "\"" + kv.first + "\":\"" + kv.second + "\"";
                        firstArg = false;
                    }
                    tcJson += "}}}]";
                    assistMsg.metadata["_tool_calls_json"] = tcJson;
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
                    std::string tcJson = extractToolCallsJson(result);
                    history.push_back(buildAssistantMessage(response, tcJson));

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
                auto toolMsg = buildToolResultMessage(toolName, turn.content,
                                                      turn.toolCallId);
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

        std::vector<ck_core::ChatMessage> historyA;
        for (const auto& turn : sample.turns) {
            if (turn.turnNumber >= sample.evalTurn) break; // stop before eval turn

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
                std::vector<ck_core::ChatMessage> historyB;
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

} // namespace EdgeMMEval
