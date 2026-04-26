#include <memory/version.h>

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtSettings.h>

#include <cxxopts.hpp>
#include <iostream>
#include <string>
#include <vector>

#include "LiteRtChatCompletion.h"
#include "LiteRtEmbedding.h"
#include "LiteRtTextGeneration.h"

namespace {

com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator parseAccelerator(
    const std::string& s) {
  using com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator;
  if (s == "gpu") {
    return LiteRtAccelerator::GPU;
  }
  if (s == "npu") {
    return LiteRtAccelerator::NPU;
  }
  if (s == "auto") {
    return LiteRtAccelerator::AUTO;
  }
  return LiteRtAccelerator::CPU;
}

}  // namespace

int main(int argc, char* argv[]) {
  cxxopts::Options options(*argv, "CortexKernel LiteRt smoke utility");
  std::string mode = "chat";
  std::string modelPath =
      "third_party/models/litert-community__gemma-4-E2B-it-litert-lm/gemma-4-E2B-it.litertlm";
  std::string prompt = "What is 2 + 2? Answer in one word.";
  std::string accelerator = "cpu";

  // clang-format off
  options.add_options()
    ("h,help", "Show help")
    ("v,version", "Print the current version number")
    ("mode", "Mode: chat|generate|embed", cxxopts::value(mode)->default_value("chat"))
    ("model-path", "Path to .litertlm model file", cxxopts::value(modelPath)->default_value(modelPath))
    ("accelerator", "LiteRT backend: cpu|gpu|npu|auto (default cpu for stable local smoke runs; auto tries GPU -> NPU -> CPU, gpu path is enabled only for macOS LiteRT-LM Metal builds)", cxxopts::value(accelerator)->default_value("cpu"))
    ("prompt", "Prompt/text for generate/embed modes", cxxopts::value(prompt)->default_value(prompt))
  ;
  // clang-format on

  auto result = options.parse(argc, argv);

  if (result["help"].as<bool>()) {
    std::cout << options.help() << std::endl;
    return 0;
  }

  if (result["version"].as<bool>()) {
    std::cout << "CortexKernel, version " << CORTEXKERNELMEMORY_VERSION
              << std::endl;
    return 0;
  }

  const auto acc = parseAccelerator(accelerator);

  if (mode == "chat") {
    cortexkernel::litertlm::LiteRtChatCompletion::Config cfg;
    cfg.modelId = "gemma-4-E2B-it";
    cfg.engineConfig.modelPath = modelPath;
    cfg.engineConfig.accelerator = acc;
    auto connector = std::make_shared<cortexkernel::litertlm::LiteRtChatCompletion>(cfg);

    com::cortexswarm::cortexkernel::core::ChatMessage userMsg;
    userMsg.role = com::cortexswarm::cortexkernel::core::ChatRole::USER;
    com::cortexswarm::cortexkernel::core::ContentPart part;
    part.type = com::cortexswarm::cortexkernel::core::ContentPartType::TEXT;
    part.text = prompt;
    userMsg.parts = {part};

    com::cortexswarm::cortexkernel::core::ExecutionSettings settings;
    settings.max_tokens = 32;
    settings.temperature = 0.0f;
    const auto result = connector->run_completion({userMsg}, settings);
    if (result.text.empty()) {
      std::cerr << "FAIL: empty response\n";
      return 1;
    }
    std::cout << "Response: " << result.text << "\nPASS\n";
    return 0;
  }

  if (mode == "generate") {
    cortexkernel::litertlm::LiteRtTextGeneration::Config cfg;
    cfg.modelId = "gemma-4-E2B-it";
    cfg.engineConfig.modelPath = modelPath;
    cfg.engineConfig.accelerator = acc;
    auto connector = std::make_shared<cortexkernel::litertlm::LiteRtTextGeneration>(cfg);
    com::cortexswarm::cortexkernel::core::ExecutionSettings settings;
    const auto result = connector->run_generation(prompt, settings);
    if (result.text.empty()) {
      std::cerr << "FAIL: empty response\n";
      return 1;
    }
    std::cout << "Response: " << result.text << "\nPASS\n";
    return 0;
  }

  if (mode == "embed") {
    cortexkernel::litertlm::LiteRtEmbedding::Config cfg;
    cfg.modelId = "gemma-4-E2B-it";
    cfg.sessionConfig.modelPath = modelPath;
    cfg.sessionConfig.accelerator = acc;
    cfg.sessionConfig.embeddingDimension = 256;
    auto connector = std::make_shared<cortexkernel::litertlm::LiteRtEmbedding>(cfg);
    const auto vector = connector->generate_embedding(prompt);
    if (vector.empty()) {
      std::cerr << "FAIL: empty embedding\n";
      return 1;
    }
    std::cout << "Embedding size: " << vector.size() << "\nPASS\n";
    return 0;
  }

  std::cerr << "Unsupported mode: " << mode << "\n";
  return 1;
}
