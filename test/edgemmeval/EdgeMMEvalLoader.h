#pragma once

#include "EdgeMMEvalTypes.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace EdgeMMEval {

class EdgeMMEvalLoader {
public:
    // Load all samples from metadata.jsonl
    // Returns empty vector if file does not exist
    static std::vector<EdgeMMEvalSample> load(const std::string& datasetDir) {
        std::string path = datasetDir + "/metadata.jsonl";
        if (!std::filesystem::exists(path)) { return {}; }

        std::vector<EdgeMMEvalSample> samples;
        std::ifstream file(path);
        if (!file.is_open()) { return {}; }

        std::string line;
        while (std::getline(file, line)) {
            if (line.empty()) { continue; }
            auto sample = parseLine(line, datasetDir);
            if (sample.has_value()) {
                samples.push_back(std::move(sample.value()));
            }
        }
        return samples;
    }

    // Load samples filtered by modality
    static std::vector<EdgeMMEvalSample> loadByModality(const std::string& datasetDir,
                                                         const std::string& modality) {
        auto all = load(datasetDir);
        std::vector<EdgeMMEvalSample> filtered;
        for (auto& s : all) {
            if (s.modality == modality) {
                filtered.push_back(std::move(s));
            }
        }
        return filtered;
    }

    // Check if dataset exists
    static bool datasetExists(const std::string& datasetDir) {
        return std::filesystem::exists(datasetDir + "/metadata.jsonl");
    }

private:
    // Parse one JSONL line into a sample
    static std::optional<EdgeMMEvalSample> parseLine(const std::string& line,
                                                      const std::string& datasetDir) {
        if (line.empty() || line[0] != '{') { return std::nullopt; }

        try {
            EdgeMMEvalSample sample;
            sample.testId = extractString(line, "test_id");
            sample.modality = extractString(line, "modality");
            sample.fileName = extractString(line, "file_name");
            sample.prompt = extractString(line, "prompt");
            sample.reference = extractString(line, "reference");
            sample.referenceVariants = extractStringArray(line, "reference_variants");
            sample.task = extractString(line, "task");
            sample.concern = extractString(line, "concern");
            sample.constraintType = extractString(line, "constraint_type");
            sample.constraint = extractString(line, "constraint");
            sample.referenceTool = extractString(line, "reference_tool");
            sample.referenceArgs = extractArgs(line, "reference_args");
            sample.evalTurn = extractInt(line, "eval_turn", 0);
            sample.note = extractString(line, "note");
            sample.scoringMode = extractString(line, "scoring_mode");
            sample.inputModality = extractString(line, "input_modality");
            sample.tools = extractTools(line);
            sample.turns = extractTurns(line, datasetDir);
            detectFixtureRequirements(sample);
            return sample;
        } catch (const std::exception& ex) {
            std::cerr << "[EdgeMMEvalLoader] Failed to parse line: " << ex.what()
                      << "\n  Line preview: " << line.substr(0, 100) << "\n";
            return std::nullopt;
        }
    }

    // Decode a \uXXXX JSON unicode escape to UTF-8 bytes.
    // Returns number of source characters consumed (6 for \uXXXX, 2 fallback).
    static int decodeUnicodeEscape(const std::string& s, size_t pos, std::string& out) {
        // pos is the index of '\'; s[pos+1] == 'u'
        if (pos + 5 >= s.size()) {
            out += 'u';
            return 2;
        }
        char h[5] = {s[pos + 2], s[pos + 3], s[pos + 4], s[pos + 5], '\0'};
        for (int k = 0; k < 4; k++) {
            if (!static_cast<bool>(std::isxdigit(static_cast<unsigned char>(h[k])))) {
                out += 'u';
                return 2;
            }
        }
        auto cp = static_cast<unsigned int>(std::stoul(h, nullptr, 16));
        if (cp < 0x80U) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800U) {
            out += static_cast<char>(0xC0U | (cp >> 6U));
            out += static_cast<char>(0x80U | (cp & 0x3FU));
        } else {
            out += static_cast<char>(0xE0U | (cp >> 12U));
            out += static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU));
            out += static_cast<char>(0x80U | (cp & 0x3FU));
        }
        return 6;
    }

    // Extract a string value for the given key from a JSON object string.
    // Returns "" if key not found or value is null.
    static std::string extractString(const std::string& json, const std::string& key) {
        std::string search = "\"" + key + "\"";
        auto pos = json.find(search);
        if (pos == std::string::npos) { return ""; }

        auto colon = json.find(':', pos + search.size());
        if (colon == std::string::npos) { return ""; }

        // Skip whitespace after colon
        size_t valueStart = colon + 1;
        while (valueStart < json.size() &&
               (json[valueStart] == ' ' || json[valueStart] == '\t')) {
            valueStart++;
        }
        if (valueStart >= json.size()) { return ""; }

        // Check for null
        if (json.substr(valueStart, 4) == "null") { return ""; }

        // Check for quoted string
        if (json[valueStart] != '"') { return ""; }

        // Find closing quote, handling escape sequences
        std::string result;
        size_t i = valueStart + 1;
        while (i < json.size()) {
            if (json[i] == '\\' && i + 1 < json.size()) {
                char next = json[i + 1];
                if (next == '"') {
                    result += '"';
                    i += 2;
                } else if (next == '\\') {
                    result += '\\';
                    i += 2;
                } else if (next == 'n') {
                    result += '\n';
                    i += 2;
                } else if (next == 't') {
                    result += '\t';
                    i += 2;
                } else if (next == 'r') {
                    result += '\r';
                    i += 2;
                } else if (next == 'u') {
                    i += static_cast<size_t>(decodeUnicodeEscape(json, i, result));
                } else {
                    result += next;
                    i += 2;
                }
            } else if (json[i] == '"') {
                break;
            } else {
                result += json[i];
                i++;
            }
        }
        return result;
    }

    // Extract a JSON array of strings
    static std::vector<std::string> extractStringArray(const std::string& json,
                                                        const std::string& key) {
        std::vector<std::string> result;
        std::string search = "\"" + key + "\"";
        auto pos = json.find(search);
        if (pos == std::string::npos) { return result; }

        auto colon = json.find(':', pos + search.size());
        if (colon == std::string::npos) { return result; }

        auto arrStart = json.find('[', colon);
        if (arrStart == std::string::npos) { return result; }

        auto arrEnd = json.find(']', arrStart);
        if (arrEnd == std::string::npos) { return result; }

        // Extract quoted strings within the array
        size_t i = arrStart + 1;
        while (i < arrEnd) {
            auto q1 = json.find('"', i);
            if (q1 == std::string::npos || q1 >= arrEnd) { break; }
            std::string item;
            size_t j = q1 + 1;
            while (j < json.size() && j < arrEnd + 1) {
                if (json[j] == '\\' && j + 1 < json.size()) {
                    char next = json[j + 1];
                    if (next == '"') { item += '"'; j += 2; }
                    else if (next == '\\') { item += '\\'; j += 2; }
                    else if (next == 'n') { item += '\n'; j += 2; }
                    else if (next == 't') { item += '\t'; j += 2; }
                    else if (next == 'u') {
                        j += static_cast<size_t>(decodeUnicodeEscape(json, j, item));
                    }
                    else { item += next; j += 2; }
                } else if (json[j] == '"') {
                    break;
                } else {
                    item += json[j];
                    j++;
                }
            }
            result.push_back(item);
            i = j + 1;
        }
        return result;
    }

    static int extractInt(const std::string& json, const std::string& key,
                           int defaultVal = 0) {
        std::string search = "\"" + key + "\"";
        auto pos = json.find(search);
        if (pos == std::string::npos) { return defaultVal; }

        auto colon = json.find(':', pos + search.size());
        if (colon == std::string::npos) { return defaultVal; }

        size_t valueStart = colon + 1;
        while (valueStart < json.size() &&
               (json[valueStart] == ' ' || json[valueStart] == '\t')) {
            valueStart++;
        }
        if (valueStart >= json.size()) { return defaultVal; }
        if (!static_cast<bool>(std::isdigit(static_cast<unsigned char>(json[valueStart]))) &&
            json[valueStart] != '-') {
            return defaultVal;
        }

        try {
            return std::stoi(json.substr(valueStart));
        } catch (...) {
            return defaultVal;
        }
    }

    // Extract a string-keyed map from a JSON object field
    // NOLINTNEXTLINE(readability-function-cognitive-complexity)
    static std::map<std::string, std::string> extractArgs(const std::string& json,
                                                           const std::string& key) {
        std::map<std::string, std::string> result;
        std::string search = "\"" + key + "\"";
        auto pos = json.find(search);
        if (pos == std::string::npos) { return result; }

        auto colon = json.find(':', pos + search.size());
        if (colon == std::string::npos) { return result; }

        size_t valueStart = colon + 1;
        while (valueStart < json.size() &&
               (json[valueStart] == ' ' || json[valueStart] == '\t')) {
            valueStart++;
        }
        if (valueStart >= json.size() || json[valueStart] != '{') { return result; }

        // Find the matching closing brace
        int depth = 1;
        size_t i = valueStart + 1;
        while (i < json.size() && depth > 0) {
            if (json[i] == '{') { depth++; }
            else if (json[i] == '}') { depth--; }
            i++;
        }
        std::string obj = json.substr(valueStart + 1, i - valueStart - 2);

        // Parse key-value pairs from the object
        size_t p = 0;
        while (p < obj.size()) {
            auto q1 = obj.find('"', p);
            if (q1 == std::string::npos) { break; }
            auto q2 = obj.find('"', q1 + 1);
            if (q2 == std::string::npos) { break; }
            std::string k = obj.substr(q1 + 1, q2 - q1 - 1);

            auto c2 = obj.find(':', q2);
            if (c2 == std::string::npos) { break; }
            size_t vs = c2 + 1;
            while (vs < obj.size() && (obj[vs] == ' ' || obj[vs] == '\t')) { vs++; }

            std::string v;
            if (vs < obj.size() && obj[vs] == '"') {
                size_t j = vs + 1;
                while (j < obj.size()) {
                    if (obj[j] == '\\' && j + 1 < obj.size()) {
                        v += obj[j + 1];
                        j += 2;
                    } else if (obj[j] == '"') {
                        break;
                    } else {
                        v += obj[j];
                        j++;
                    }
                }
                p = j + 1;
            } else {
                // Non-string value (number, bool, etc.)
                size_t vEnd = vs;
                while (vEnd < obj.size() && obj[vEnd] != ',' && obj[vEnd] != '}' &&
                       obj[vEnd] != '\n') {
                    vEnd++;
                }
                v = obj.substr(vs, vEnd - vs);
                // trim
                while (!v.empty() && (v.back() == ' ' || v.back() == '\t')) { v.pop_back(); }
                p = vEnd + 1;
            }
            if (!k.empty()) {
                result[k] = v;
            }
        }
        return result;
    }

    // Extract the turns array from a JSON line
    // NOLINTNEXTLINE(readability-function-cognitive-complexity)
    static std::vector<Turn> extractTurns(const std::string& json,
                                           const std::string& datasetDir) {
        std::vector<Turn> turns;
        (void)datasetDir;

        auto pos = json.find("\"turns\"");
        if (pos == std::string::npos) { return turns; }

        auto arrStart = json.find('[', pos);
        if (arrStart == std::string::npos) { return turns; }

        // Find matching ']'
        int depth = 1;
        size_t i = arrStart + 1;
        while (i < json.size() && depth > 0) {
            if (json[i] == '[') { depth++; }
            else if (json[i] == ']') { depth--; }
            i++;
        }
        std::string arrContent = json.substr(arrStart, i - arrStart);

        // Parse individual turn objects: find each { ... }
        size_t p = 1; // skip '['
        while (p < arrContent.size()) {
            auto objStart = arrContent.find('{', p);
            if (objStart == std::string::npos) { break; }

            int od = 1;
            size_t j = objStart + 1;
            while (j < arrContent.size() && od > 0) {
                if (arrContent[j] == '{') { od++; }
                else if (arrContent[j] == '}') { od--; }
                j++;
            }
            std::string turnJson = arrContent.substr(objStart, j - objStart);

            Turn turn;
            turn.turnNumber = extractInt(turnJson, "turn", 0);
            turn.role = extractString(turnJson, "role");
            turn.mediaType = extractString(turnJson, "media_type");
            turn.media = extractString(turnJson, "media");
            turn.toolCallId = extractString(turnJson, "tool_call_id");

            // content can be null (for pre-populated tool call turns)
            std::string contentKey = "\"content\"";
            auto contentPos = turnJson.find(contentKey);
            if (contentPos != std::string::npos) {
                auto ccolon = turnJson.find(':', contentPos + contentKey.size());
                if (ccolon != std::string::npos) {
                    size_t vs = ccolon + 1;
                    while (vs < turnJson.size() &&
                           (turnJson[vs] == ' ' || turnJson[vs] == '\t')) {
                        vs++;
                    }
                    if (vs < turnJson.size() && turnJson.substr(vs, 4) == "null") {
                        turn.content = "";
                    } else {
                        turn.content = extractString(turnJson, "content");
                    }
                }
            }

            // Check for pre-populated tool_calls
            auto tcPos = turnJson.find("\"tool_calls\"");
            if (tcPos != std::string::npos) {
                auto tcArrStart = turnJson.find('[', tcPos);
                if (tcArrStart != std::string::npos) {
                    // Find inner tool call object
                    auto tcObjStart = turnJson.find('{', tcArrStart);
                    if (tcObjStart != std::string::npos) {
                        int tcd = 1;
                        size_t k = tcObjStart + 1;
                        while (k < turnJson.size() && tcd > 0) {
                            if (turnJson[k] == '{') { tcd++; }
                            else if (turnJson[k] == '}') { tcd--; }
                            k++;
                        }
                        std::string tcJson = turnJson.substr(tcObjStart, k - tcObjStart);
                        turn.hasPrePopulatedToolCall = true;
                        turn.prePopToolCallId = extractString(tcJson, "id");
                        // Function name is nested: "function": {"name": "..."}
                        auto fnPos = tcJson.find("\"function\"");
                        if (fnPos != std::string::npos) {
                            auto fnObjStart = tcJson.find('{', fnPos + 10);
                            if (fnObjStart != std::string::npos) {
                                int fnd = 1;
                                size_t fk = fnObjStart + 1;
                                while (fk < tcJson.size() && fnd > 0) {
                                    if (tcJson[fk] == '{') { fnd++; }
                                    else if (tcJson[fk] == '}') { fnd--; }
                                    fk++;
                                }
                                std::string fnJson =
                                    tcJson.substr(fnObjStart, fk - fnObjStart);
                                turn.prePopToolName = extractString(fnJson, "name");
                                // Extract arguments sub-object
                                auto argsPos = fnJson.find("\"arguments\"");
                                if (argsPos != std::string::npos) {
                                    auto argsObjStart = fnJson.find('{', argsPos);
                                    if (argsObjStart != std::string::npos) {
                                        int ad = 1;
                                        size_t ak = argsObjStart + 1;
                                        while (ak < fnJson.size() && ad > 0) {
                                            if (fnJson[ak] == '{') { ad++; }
                                            else if (fnJson[ak] == '}') { ad--; }
                                            ak++;
                                        }
                                        std::string argsJson =
                                            fnJson.substr(argsObjStart,
                                                          ak - argsObjStart);
                                        turn.prePopToolArgs =
                                            extractArgsFromObject(argsJson);
                                    }
                                }
                            }
                        }
                    }
                }
            }

            turns.push_back(turn);
            p = j;
        }
        return turns;
    }

    // Helper: parse key-value pairs from a JSON object string (already stripped of outer {})
    // NOLINTNEXTLINE(readability-function-cognitive-complexity)
    static std::map<std::string, std::string> extractArgsFromObject(
        const std::string& objJson) {
        std::map<std::string, std::string> result;
        size_t p = 1; // skip '{'
        while (p < objJson.size()) {
            auto q1 = objJson.find('"', p);
            if (q1 == std::string::npos) { break; }
            auto q2 = objJson.find('"', q1 + 1);
            if (q2 == std::string::npos) { break; }
            std::string k = objJson.substr(q1 + 1, q2 - q1 - 1);

            auto c2 = objJson.find(':', q2);
            if (c2 == std::string::npos) { break; }
            size_t vs = c2 + 1;
            while (vs < objJson.size() &&
                   (objJson[vs] == ' ' || objJson[vs] == '\t')) {
                vs++;
            }

            std::string v;
            if (vs < objJson.size() && objJson[vs] == '"') {
                size_t j = vs + 1;
                while (j < objJson.size()) {
                    if (objJson[j] == '\\' && j + 1 < objJson.size()) {
                        v += objJson[j + 1];
                        j += 2;
                    } else if (objJson[j] == '"') {
                        break;
                    } else {
                        v += objJson[j];
                        j++;
                    }
                }
                p = j + 1;
            } else {
                size_t vEnd = vs;
                while (vEnd < objJson.size() && objJson[vEnd] != ',' &&
                       objJson[vEnd] != '}') {
                    vEnd++;
                }
                v = objJson.substr(vs, vEnd - vs);
                while (!v.empty() && (v.back() == ' ' || v.back() == '\t')) { v.pop_back(); }
                p = vEnd + 1;
            }
            if (!k.empty()) { result[k] = v; }
        }
        return result;
    }

    // Extract tool definitions from "tools" array
    // NOLINTNEXTLINE(readability-function-cognitive-complexity)
    static std::vector<ToolDefinition> extractTools(const std::string& json) {
        std::vector<ToolDefinition> tools;

        auto pos = json.find("\"tools\"");
        if (pos == std::string::npos) { return tools; }

        auto arrStart = json.find('[', pos);
        if (arrStart == std::string::npos) { return tools; }

        // Find matching ']'
        int depth = 1;
        size_t i = arrStart + 1;
        while (i < json.size() && depth > 0) {
            if (json[i] == '[') { depth++; }
            else if (json[i] == ']') { depth--; }
            i++;
        }
        std::string arrContent = json.substr(arrStart, i - arrStart);

        // Parse individual tool objects
        size_t p = 1;
        while (p < arrContent.size()) {
            auto objStart = arrContent.find('{', p);
            if (objStart == std::string::npos) { break; }

            int od = 1;
            size_t j = objStart + 1;
            while (j < arrContent.size() && od > 0) {
                if (arrContent[j] == '{') { od++; }
                else if (arrContent[j] == '}') { od--; }
                j++;
            }
            std::string toolJson = arrContent.substr(objStart, j - objStart);

            // Tool is nested: {"type":"function","function":{"name":"...","description":"...","parameters":{...}}}
            ToolDefinition td;
            auto fnPos = toolJson.find("\"function\"");
            if (fnPos != std::string::npos) {
                auto fnObjStart = toolJson.find('{', fnPos + 10);
                if (fnObjStart != std::string::npos) {
                    int fnd = 1;
                    size_t fk = fnObjStart + 1;
                    while (fk < toolJson.size() && fnd > 0) {
                        if (toolJson[fk] == '{') { fnd++; }
                        else if (toolJson[fk] == '}') { fnd--; }
                        fk++;
                    }
                    std::string fnJson = toolJson.substr(fnObjStart, fk - fnObjStart);
                    td.name = extractString(fnJson, "name");
                    td.description = extractString(fnJson, "description");
                    // Store the entire parameters sub-object as JSON string
                    auto paramsPos = fnJson.find("\"parameters\"");
                    if (paramsPos != std::string::npos) {
                        auto paramsStart = fnJson.find('{', paramsPos);
                        if (paramsStart != std::string::npos) {
                            int pd = 1;
                            size_t pk = paramsStart + 1;
                            while (pk < fnJson.size() && pd > 0) {
                                if (fnJson[pk] == '{') { pd++; }
                                else if (fnJson[pk] == '}') { pd--; }
                                pk++;
                            }
                            td.parametersJson = fnJson.substr(paramsStart, pk - paramsStart);
                        }
                    }
                }
            }
            if (!td.name.empty()) {
                tools.push_back(td);
            }
            p = j;
        }
        return tools;
    }

    static void detectFixtureRequirements(EdgeMMEvalSample& sample) {
        if (!sample.fileName.empty()) {
            if (sample.fileName.find("images/") == 0) {
                sample.requiresImage = true;
            } else if (sample.fileName.find("audio/") == 0) {
                sample.requiresAudio = true;
            }
        }
        for (const auto& turn : sample.turns) {
            if (turn.mediaType == "image") { sample.requiresImage = true; }
            if (turn.mediaType == "audio") { sample.requiresAudio = true; }
        }
    }
};

} // namespace EdgeMMEval
