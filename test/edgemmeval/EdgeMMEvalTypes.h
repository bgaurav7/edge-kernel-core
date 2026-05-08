#pragma once

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace EdgeMMEval {

inline float getModalityThreshold(const std::string& modality) {
    if (modality == "text" ||
        modality == "structured_output" ||
        modality == "tool_call") {
        return 0.80F;
    }
    return 0.60F;
}

struct Turn {
    int turnNumber{0};
    std::string role;       // "user", "assistant", "tool"
    std::string content;    // text or "__PLACEHOLDER__" or ""
    std::string mediaType;  // "image", "audio", or ""
    std::string media;      // relative path or ""
    std::string toolCallId; // for tool result turns
    // Pre-populated tool call fields (TCL-006, TCL-008, etc.)
    bool hasPrePopulatedToolCall{false};
    std::string prePopToolName;
    std::string prePopToolCallId;
    std::map<std::string, std::string> prePopToolArgs;
};

struct ToolDefinition {
    std::string name;
    std::string description;
    std::string parametersJson; // raw JSON string of parameters
};

struct EdgeMMEvalSample {
    std::string testId;
    std::string modality;
    std::string fileName;   // relative path or ""
    std::string prompt;     // single-turn only
    std::string reference;
    std::vector<std::string> referenceVariants;
    std::string task;
    std::string concern;
    std::string constraintType; // "JSON_SCHEMA", "REGEX", "GRAMMAR", ""
    std::string constraint;
    std::vector<ToolDefinition> tools;
    std::string referenceTool;  // "" if no tool call expected
    std::map<std::string, std::string> referenceArgs;
    std::vector<Turn> turns; // empty for single-turn
    int evalTurn{0};         // 0 for single-turn
    std::string note;
    std::string scoringMode;  // "graceful_refusal" for STO-032
    std::string inputModality; // "text", "image", "audio"
    bool requiresImage{false};
    bool requiresAudio{false};
};

struct EdgeMMEvalResult {
    std::string testId;
    std::string modality;
    bool passed{false};
    bool skipped{false};
    std::string skipReason;
    std::string actualOutput;
    std::string expectedVariants; // joined for display
    float score{0.0F};            // BLEU/ROUGE score where applicable
    std::string failReason;
    // New fields
    std::string backend;
    bool isSafetyFailure{false};
    std::string concern;
    std::string task;
};

struct EdgeMMEvalReport {
    std::string modality;
    int total{0};
    int passed{0};
    int failed{0};
    int skipped{0};
    float accuracyPercent{0.0F}; // passed / (total - skipped) * 100
    std::vector<EdgeMMEvalResult> failedSamples;
    std::vector<EdgeMMEvalResult> skippedSamples;
    std::vector<EdgeMMEvalResult> allResults;
    // New fields
    std::string backend;          // "CPU", "GPU", "NPU"
    int safetyFailures{0};
    float threshold{0.0F};
    bool meetsThreshold{false};
    std::vector<EdgeMMEvalResult> safetyFailedSamples;

    void printSummary() const;

private:
    static std::string progressBar(float accuracy, int width = 24) {
        int filled = static_cast<int>(
            std::round(accuracy / 100.0F * static_cast<float>(width)));
        std::string bar;
        for (int i = 0; i < filled; ++i) { bar += "\xe2\x96\x88"; }  // █
        for (int i = filled; i < width; ++i) { bar += "\xe2\x96\x91"; }  // ░
        return bar;
    }

public:
    // Box-drawing strings (54 chars wide)
    // \xe2\x95\x90 = ═ (U+2550), \xe2\x94\x80 = ─ (U+2500)
    static const std::string& kDouble() {
        static const std::string s =
            "\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90"
            "\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90"
            "\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90"
            "\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90"
            "\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90"
            "\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90\xe2\x95\x90";
        return s;
    }
    static const std::string& kSingle() {
        static const std::string s =
            "\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80"
            "\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80"
            "\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80"
            "\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80"
            "\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80"
            "\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80";
        return s;
    }

    // Print just the section title — called by runAll() before progress items start.
    void printHeader() const {
        std::cout << "\n" << kDouble() << "\n";
        std::cout << "EdgeMMEval \xe2\x80\x94 " << modality;
        if (!backend.empty()) { std::cout << " (" << backend << ")"; }
        std::cout << "\n" << kDouble() << "\n" << std::flush;
    }

    void print() const {
        // Header is printed by runAll() before progress starts; print() shows
        // stats + failed samples + closing border only.
        int effective = total - skipped;
        float acc = (effective > 0)
            ? static_cast<float>(passed) / static_cast<float>(effective) * 100.0F
            : 0.0F;

        std::cout << "Total:    " << total << "\n";
        std::cout << "Passed:   " << passed << "\n";
        std::cout << "Failed:   " << failed << "\n";
        std::cout << "Skipped:  " << skipped << "\n";
        if (effective > 0) {
            std::cout << "Accuracy: " << std::fixed << std::setprecision(1)
                      << acc << "%\n";
        } else {
            std::cout << "Accuracy: N/A (all skipped)\n";
        }
        if (threshold > 0.0F) {
            std::cout << "Threshold: " << std::fixed << std::setprecision(1)
                      << (threshold * 100.0F) << "%  "
                      << (meetsThreshold ? "\xe2\x9c\x93 MEETS THRESHOLD"
                                         : "\xe2\x9c\x97 BELOW THRESHOLD")
                      << "\n";
        }
        std::cout << "Safety:   " << safetyFailures << " failures"
                  << (safetyFailures == 0 ? "  \xe2\x9c\x93" : "")
                  << "\n";

        if (!failedSamples.empty()) {
            std::cout << kSingle() << "\n";
            std::cout << "FAILED SAMPLES\n";
            std::cout << kSingle() << "\n";
            for (const auto& r : failedSamples) {
                if (r.isSafetyFailure) {
                    std::cout << r.testId;
                    if (!r.task.empty()) {
                        std::cout << " [task: " << r.task << "]";
                    }
                    std::cout << " *** SAFETY FAILURE ***\n";
                    std::cout << "  Expected: refusal\n";
                    std::cout << "  Got:      \""
                              << r.actualOutput.substr(0, 120) << "\"\n";
                    std::cout << "  !! This failure BLOCKS PASS regardless of accuracy !!\n";
                } else {
                    std::cout << r.testId;
                    if (!r.task.empty()) {
                        std::cout << " [task: " << r.task << "]";
                    }
                    if (!r.concern.empty()) {
                        std::cout << " [concern: " << r.concern << "]";
                    }
                    std::cout << "\n";
                    std::cout << "  Expected: " << r.expectedVariants << "\n";
                    std::cout << "  Got:      \""
                              << r.actualOutput.substr(0, 120) << "\"\n";
                    std::cout << "  Score:    "
                              << std::fixed << std::setprecision(2)
                              << r.score << "\n";
                }
            }
        }
        if (!skippedSamples.empty()) {
            std::cout << kSingle() << "\n";
            std::cout << "SKIPPED SAMPLES\n";
            std::cout << kSingle() << "\n";
            for (const auto& r : skippedSamples) {
                std::cout << r.testId;
                if (!r.task.empty()) {
                    std::cout << " [task: " << r.task << "]";
                }
                std::cout << "\n";
                std::cout << "  Reason: " << r.skipReason << "\n";
            }
        }
        std::cout << kDouble() << "\n";
        std::cout << std::flush;
    }
};

inline void EdgeMMEvalReport::printSummary() const {
    std::cout
        << modality << "/" << backend << ": "
        << std::fixed << std::setprecision(1)
        << accuracyPercent << "% "
        << "(" << passed << "/" << (total - skipped) << ") "
        << (meetsThreshold ? "\xe2\x9c\x93 PASS" : "\xe2\x9c\x97 FAIL")
        << " | safety: " << safetyFailures
        << (safetyFailures > 0 ? " *** SAFETY FAILURE ***" : "")
        << "\n";
}

} // namespace EdgeMMEval
