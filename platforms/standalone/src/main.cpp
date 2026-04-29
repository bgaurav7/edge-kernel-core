#include <memory/version.h>

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtSettings.h>
#include <com/cortexswarm/cortexkernel/core/StreamChunk.h>
#include <com/cortexswarm/cortexkernel/core/StreamingListener.h>
#include <com/cortexswarm/cortexkernel/core/TokenUsage.h>

#include <cxxopts.hpp>
#include <iostream>
#include <string>
#include <thread>
#include <vector>
#include <condition_variable>
#include <mutex>
#include <optional>

#include "LiteRtChatCompletion.h"
#include "LiteRtEmbedding.h"
#include "LiteRtEnginePool.h"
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
  std::string accelerator = "auto";

  std::string modelBPath = "";

  // clang-format off
  options.add_options()
    ("h,help", "Show help")
    ("v,version", "Print the current version number")
    ("mode", "Mode: chat|generate|embed|pool|stream", cxxopts::value(mode)->default_value("chat"))
    ("model-path", "Path to .litertlm model file", cxxopts::value(modelPath)->default_value(modelPath))
    ("model-b", "Second model path for --mode pool", cxxopts::value(modelBPath)->default_value(""))
    ("accelerator", "LiteRT backend: cpu|gpu|npu|auto", cxxopts::value(accelerator)->default_value("auto"))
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

    namespace core = com::cortexswarm::cortexkernel::core;

    auto makeUserMsg = [](const std::string& text) {
      core::ChatMessage msg;
      msg.role = core::ChatRole::USER;
      core::ContentPart part;
      part.type = core::ContentPartType::TEXT;
      part.text = text;
      msg.parts = {part};
      return msg;
    };
    auto makeAssistantMsg = [](const std::string& text) {
      core::ChatMessage msg;
      msg.role = core::ChatRole::ASSISTANT;
      core::ContentPart part;
      part.type = core::ContentPartType::TEXT;
      part.text = text;
      msg.parts = {part};
      return msg;
    };

    core::ExecutionSettings settings;
    settings.max_tokens = 64;

    // Turn 1
    const std::string turn1 = "My name is Alex.";
    std::cout << "[chat] Turn 1: \"" << turn1 << "\"\n";
    auto r1 = connector->run_completion({makeUserMsg(turn1)}, settings);
    if (r1.text.empty()) {
      std::cerr << "FAIL: empty response on turn 1\n";
      return 1;
    }
    std::cout << "[chat] Response 1: " << r1.text << "\n";

    // Turn 2
    const std::string turn2 = "What is my name?";
    std::cout << "[chat] Turn 2: \"" << turn2 << "\"\n";
    auto r2 = connector->run_completion(
        {makeUserMsg(turn1), makeAssistantMsg(r1.text), makeUserMsg(turn2)}, settings);
    if (r2.text.empty()) {
      std::cerr << "FAIL: empty response on turn 2\n";
      return 1;
    }
    std::cout << "[chat] Response 2: " << r2.text << "\n";
    if (r2.text.find("Alex") == std::string::npos) {
      std::cerr << "FAIL: turn 2 response does not contain \"Alex\"\n";
      return 1;
    }

    // Turn 3
    const std::string turn3 = "Say my name one more time.";
    std::cout << "[chat] Turn 3: \"" << turn3 << "\"\n";
    auto r3 = connector->run_completion(
        {makeUserMsg(turn1), makeAssistantMsg(r1.text), makeUserMsg(turn2),
         makeAssistantMsg(r2.text), makeUserMsg(turn3)},
        settings);
    if (r3.text.empty()) {
      std::cerr << "FAIL: empty response on turn 3\n";
      return 1;
    }
    std::cout << "[chat] Response 3: " << r3.text << "\n";
    if (r3.text.find("Alex") == std::string::npos) {
      std::cerr << "FAIL: turn 3 response does not contain \"Alex\"\n";
      return 1;
    }

    std::cout << "[chat] finishReason: STOP\n[chat] PASS\n";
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

  if (mode == "pool") {
#ifndef CK_WITH_LITERTLM
    std::cerr << "FAIL: pool mode requires CK_WITH_LITERTLM build\n";
    return 1;
#else
    if (modelBPath.empty()) {
      std::cerr << "FAIL: --mode pool requires --model-b <path>\n";
      return 1;
    }

    namespace ck = cortexkernel::litertlm;

    ck::LiteRtEnginePoolConfig poolCfg;
    poolCfg.maxLoadedModels = 2;

    auto pool = std::make_shared<ck::LiteRtEnginePool>(poolCfg);

    ck::LiteRtEngineKey keyA{modelPath, acc, false, false};
    ck::LiteRtEngineKey keyB{modelBPath, acc, false, false};
    ck::EngineConfig cfgA;
    cfgA.modelPath = modelPath;
    cfgA.accelerator = acc;
    ck::EngineConfig cfgB;
    cfgB.modelPath = modelBPath;
    cfgB.accelerator = acc;

    std::cout << "[pool] Loading model-a (" << accelerator << ")...\n";
    std::cout << "[pool] Loading model-b (" << accelerator << ")...\n";

    absl::StatusOr<ck::LiteRtEngineLease> leaseA{absl::UnknownError("init")};
    absl::StatusOr<ck::LiteRtEngineLease> leaseB{absl::UnknownError("init")};
    std::thread tA([&]() { leaseA = pool->acquireEngine(keyA, cfgA); });
    std::thread tB([&]() { leaseB = pool->acquireEngine(keyB, cfgB); });
    tA.join();
    tB.join();

    if (!leaseA.ok()) {
      std::cerr << "FAIL: model-a load: " << leaseA.status() << "\n";
      return 1;
    }
    if (!leaseB.ok()) {
      std::cerr << "FAIL: model-b load: " << leaseB.status() << "\n";
      return 1;
    }

    std::cout << "[pool] Both loaded. refCount: model-a=" << pool->engineRefCount(keyA)
              << ", model-b=" << pool->engineRefCount(keyB) << "\n";

    std::cout << "[pool] Releasing model-a lease...\n";
    leaseA = absl::UnknownError("released");  // destroy lease via assignment
    std::cout << "[pool] model-a state: "
              << (pool->engineState(keyA) == ck::LiteRtEngineState::IDLE ? "IDLE" : "OTHER")
              << "\n";
    std::cout << "[pool] model-b state: "
              << (pool->engineState(keyB) == ck::LiteRtEngineState::LOADED ? "LOADED" : "OTHER")
              << "\n";

    std::cout << "[pool] Triggering idle eviction...\n";
    pool->evictAllIdle();
    std::cout << "[pool] model-a state: "
              << (pool->engineState(keyA) == ck::LiteRtEngineState::UNLOADED ? "UNLOADED"
                                                                              : "OTHER")
              << "\n";
    std::cout << "[pool] model-b state: "
              << (pool->engineState(keyB) == ck::LiteRtEngineState::LOADED ? "LOADED" : "OTHER")
              << "\n";

    bool pass = pool->engineState(keyA) == ck::LiteRtEngineState::UNLOADED &&
                pool->engineState(keyB) == ck::LiteRtEngineState::LOADED;
    if (!pass) {
      std::cerr << "FAIL: unexpected pool state\n";
      return 1;
    }
    std::cout << "[pool] PASS\n";
    return 0;
#endif
  }

  if (mode == "stream") {
#ifndef CK_WITH_LITERTLM
    std::cerr << "FAIL: stream mode requires CK_WITH_LITERTLM build\n";
    return 1;
#else
    namespace core = com::cortexswarm::cortexkernel::core;

    cortexkernel::litertlm::LiteRtChatCompletion::Config cfg;
    cfg.modelId = "gemma-4-E2B-it";
    cfg.engineConfig.modelPath = modelPath;
    cfg.engineConfig.accelerator = acc;
    auto connector = std::make_shared<cortexkernel::litertlm::LiteRtChatCompletion>(cfg);

    core::ChatMessage userMsg;
    userMsg.role = core::ChatRole::USER;
    core::ContentPart part;
    part.type = core::ContentPartType::TEXT;
    part.text = prompt;
    userMsg.parts = {part};

    const std::vector<core::ChatMessage> history{userMsg};
    core::ExecutionSettings settings;
    settings.max_tokens = 128;

    // Blocking baseline
    std::cout << "[stream] Blocking: ";
    const auto blocking = connector->run_completion(history, settings);
    if (blocking.text.empty()) {
      std::cerr << "FAIL: blocking result empty\n";
      return 1;
    }
    std::cout << blocking.text << "\n";

    // Streaming
    std::string accumulated;
    int chunk_count = 0;
    bool stream_ok = false;
    std::mutex mtx;
    std::condition_variable cv;
    bool done = false;

    class StreamListener : public core::StreamingListener {
     public:
      std::string& acc;
      int& count;
      bool& ok;
      std::mutex& mtx;
      std::condition_variable& cv;
      bool& done;

      StreamListener(std::string& a, int& c, bool& o, std::mutex& m,
                     std::condition_variable& v, bool& d)
          : acc(a), count(c), ok(o), mtx(m), cv(v), done(d) {}

      void on_chunk(const core::StreamChunk& chunk) override {
        std::cout << chunk.text << std::flush;
        acc += chunk.text;
        ++count;
      }
      void on_complete(const std::optional<core::TokenUsage>&) override {
        ok = true;
        std::cout << "\n";
        std::lock_guard<std::mutex> lock(mtx);
        done = true;
        cv.notify_one();
      }
      void on_error(const std::string& msg) override {
        std::cerr << "\n[stream] ERROR: " << msg << "\n";
        std::lock_guard<std::mutex> lock(mtx);
        done = true;
        cv.notify_one();
      }
    };

    std::cout << "[stream] Streaming: ";
    connector->run_completion_streaming(
        history, settings,
        std::make_shared<StreamListener>(accumulated, chunk_count, stream_ok,
                                         mtx, cv, done));

    {
      std::unique_lock<std::mutex> lock(mtx);
      cv.wait_for(lock, std::chrono::seconds(120), [&done] { return done; });
    }

    if (!stream_ok) {
      std::cerr << "FAIL: streaming did not complete successfully\n";
      return 1;
    }
    if (chunk_count < 1) {
      std::cerr << "FAIL: no chunks received\n";
      return 1;
    }
    std::cout << "[stream] Chunks received: " << chunk_count << "\n";
    std::cout << "[stream] Accumulated: " << accumulated << "\n";
    std::cout << "[stream] Blocking:    " << blocking.text << "\n";

    const bool match = (accumulated == blocking.text);
    std::cout << "[stream] Match: " << (match ? "YES" : "NO") << "\n";
    if (!match) {
      std::cerr << "FAIL: streaming result does not match blocking result\n";
      return 1;
    }
    std::cout << "[stream] PASS\n";
    return 0;
#endif
  }

  std::cerr << "Unsupported mode: " << mode << "\n";
  return 1;
}
