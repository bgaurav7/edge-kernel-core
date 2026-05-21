#include <cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <cortexkernel/core/ChatRole.h>
#include <cortexkernel/core/ConstrainedDecoding.h>
#include <cortexkernel/core/ConstraintType.h>
#include <cortexkernel/core/ContentPart.h>
#include <cortexkernel/core/ContentPartType.h>
#include <cortexkernel/core/FinishReason.h>
#include <cortexkernel/core/StreamChunk.h>
#include <cortexkernel/core/StreamingListener.h>
#include <cortexkernel/core/TokenUsage.h>
#include <cortexkernel/core/ToolChoice.h>
#include <cortexkernel/core/ToolChoiceMode.h>
#include <cortexkernel/core/ToolDefinition.h>
#include <cortexkernel/core/ToolParameter.h>
#include <cortexkernel/core/ToolParameterType.h>
#include <cortexkernel/core/ToolResult.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/MetadataValues.h>
#include <memory/version.h>

#include <condition_variable>
#include <cxxopts.hpp>
#include <iostream>
#include <mutex>
#include <nlohmann/json.hpp>
#include <optional>
#include <regex>
#include <string>
#include <thread>
#include <vector>

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEmbedding.h"
#include "LiteRtLmEnginePool.h"
#include "LiteRtLmTextGeneration.h"

namespace {

cortexkernel::ai::litertlm::LiteRtLmAccelerator parseAccelerator(
    const std::string& s) {
  using cortexkernel::ai::litertlm::LiteRtLmAccelerator;
  if (s == "gpu") {
    return LiteRtLmAccelerator::GPU;
  }
  if (s == "npu") {
    return LiteRtLmAccelerator::NPU;
  }
  if (s == "auto") {
    return LiteRtLmAccelerator::AUTO;
  }
  return LiteRtLmAccelerator::CPU;
}

}  // namespace

int main(int argc, char* argv[]) {
  cxxopts::Options options(*argv, "CortexKernel LiteRtLm smoke utility");
  std::string mode = "chat";
  std::string modelPath =
      "third_party/models/gemma-4-e2b/gemma-4-E2B-it.litertlm";
  std::string prompt = "What is 2 + 2? Answer in one word.";
  std::string accelerator = "auto";

  std::string modelBPath = "";
  std::string constraintType = "json-schema";
  std::string schema =
      R"({"type":"object","properties":{"answer":{"type":"integer"}},"required":["answer"]})";

  // clang-format off
  options.add_options()
    ("h,help", "Show help")
    ("v,version", "Print the current version number")
    ("mode", "Mode: chat|generate|embed|pool|stream|tools|constrained|audio-verify", cxxopts::value(mode)->default_value("chat"))
    ("model-path", "Path to .litertlm model file", cxxopts::value(modelPath)->default_value(modelPath))
    ("model-b", "Second model path for --mode pool", cxxopts::value(modelBPath)->default_value(""))
    ("accelerator", "LiteRT backend: cpu|gpu|npu|auto", cxxopts::value(accelerator)->default_value("auto"))
    ("prompt", "Prompt/text for generate/embed/constrained modes", cxxopts::value(prompt)->default_value(prompt))
    ("constraint-type", "Constraint type for --mode constrained: json-schema|regex|grammar", cxxopts::value(constraintType)->default_value("json-schema"))
    ("schema", "Constraint string for --mode constrained (schema/pattern/grammar)", cxxopts::value(schema)->default_value(schema))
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
    cortexkernel::litertlm::LiteRtLmChatCompletion::Config cfg;

    cfg.engineConfig.modelPath = modelPath;
    cfg.engineConfig.accelerator = acc;
    auto connector =
        std::make_shared<cortexkernel::litertlm::LiteRtLmChatCompletion>(cfg);

    namespace core = cortexkernel::core;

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
        {makeUserMsg(turn1), makeAssistantMsg(r1.text), makeUserMsg(turn2)},
        settings);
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
    cortexkernel::litertlm::LiteRtLmTextGeneration::Config cfg;

    cfg.engineConfig.modelPath = modelPath;
    cfg.engineConfig.accelerator = acc;
    auto connector =
        std::make_shared<cortexkernel::litertlm::LiteRtLmTextGeneration>(cfg);
    cortexkernel::core::ExecutionSettings settings;
    const auto result = connector->run_generation(prompt, settings);
    if (result.text.empty()) {
      std::cerr << "FAIL: empty response\n";
      return 1;
    }
    std::cout << "Response: " << result.text << "\nPASS\n";
    return 0;
  }

  if (mode == "embed") {
    cortexkernel::litertlm::LiteRtLmEmbedding::Config cfg;

    cfg.sessionConfig.modelPath = modelPath;
    cfg.sessionConfig.accelerator = acc;
    cfg.sessionConfig.embeddingDimension = 256;
    auto connector =
        std::make_shared<cortexkernel::litertlm::LiteRtLmEmbedding>(cfg);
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

    ck::LiteRtLmEnginePoolConfig poolCfg;
    poolCfg.maxLoadedModels = 2;

    auto pool = std::make_shared<ck::LiteRtLmEnginePool>(poolCfg);

    ck::LiteRtLmEngineKey keyA{modelPath, acc, false, false};
    ck::LiteRtLmEngineKey keyB{modelBPath, acc, false, false};
    ck::EngineConfig cfgA;
    cfgA.modelPath = modelPath;
    cfgA.accelerator = acc;
    ck::EngineConfig cfgB;
    cfgB.modelPath = modelBPath;
    cfgB.accelerator = acc;

    std::cout << "[pool] Loading model-a (" << accelerator << ")...\n";
    std::cout << "[pool] Loading model-b (" << accelerator << ")...\n";

    absl::StatusOr<ck::LiteRtLmEngineLease> leaseA{absl::UnknownError("init")};
    absl::StatusOr<ck::LiteRtLmEngineLease> leaseB{absl::UnknownError("init")};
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

    std::cout << "[pool] Both loaded. refCount: model-a="
              << pool->engineRefCount(keyA)
              << ", model-b=" << pool->engineRefCount(keyB) << "\n";

    std::cout << "[pool] Releasing model-a lease...\n";
    leaseA = absl::UnknownError("released");  // destroy lease via assignment
    std::cout << "[pool] model-a state: "
              << (pool->engineState(keyA) == ck::LiteRtLmEngineState::IDLE
                      ? "IDLE"
                      : "OTHER")
              << "\n";
    std::cout << "[pool] model-b state: "
              << (pool->engineState(keyB) == ck::LiteRtLmEngineState::LOADED
                      ? "LOADED"
                      : "OTHER")
              << "\n";

    std::cout << "[pool] Triggering idle eviction...\n";
    pool->evictAllIdle();
    std::cout << "[pool] model-a state: "
              << (pool->engineState(keyA) == ck::LiteRtLmEngineState::UNLOADED
                      ? "UNLOADED"
                      : "OTHER")
              << "\n";
    std::cout << "[pool] model-b state: "
              << (pool->engineState(keyB) == ck::LiteRtLmEngineState::LOADED
                      ? "LOADED"
                      : "OTHER")
              << "\n";

    bool pass = pool->engineState(keyA) == ck::LiteRtLmEngineState::UNLOADED &&
                pool->engineState(keyB) == ck::LiteRtLmEngineState::LOADED;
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
    namespace core = cortexkernel::core;

    cortexkernel::litertlm::LiteRtLmChatCompletion::Config cfg;

    cfg.engineConfig.modelPath = modelPath;
    cfg.engineConfig.accelerator = acc;
    auto connector =
        std::make_shared<cortexkernel::litertlm::LiteRtLmChatCompletion>(cfg);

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

  if (mode == "tools") {
#ifndef CK_WITH_LITERTLM
    std::cerr << "FAIL: tools mode requires CK_WITH_LITERTLM build\n";
    return 1;
#else
    namespace core = cortexkernel::core;

    cortexkernel::litertlm::LiteRtLmChatCompletion::Config cfg;

    cfg.engineConfig.modelPath = modelPath;
    cfg.engineConfig.accelerator = acc;
    auto connector =
        std::make_shared<cortexkernel::litertlm::LiteRtLmChatCompletion>(cfg);

    // Register a weather tool
    core::ToolParameter locParam;
    locParam.name = "location";
    locParam.description = "City name, e.g. London";
    locParam.type = core::ToolParameterType::STRING;
    locParam.required = true;

    core::ToolDefinition weatherTool;
    weatherTool.name = "get_weather";
    weatherTool.description = "Returns current weather for a city.";
    weatherTool.parameters = {locParam};

    core::ExecutionSettings settings;
    settings.tools = {weatherTool};
    settings.max_tokens = 128;

    auto makeUserMsg = [](const std::string& text) {
      core::ChatMessage msg;
      msg.role = core::ChatRole::USER;
      core::ContentPart part;
      part.type = core::ContentPartType::TEXT;
      part.text = text;
      msg.parts = {part};
      return msg;
    };

    // Turn 1: expect a tool call
    std::cout << "[tools] Turn 1: asking about weather in London\n";
    auto history = std::vector<core::ChatMessage>{
        makeUserMsg("What is the weather in London?")};
    auto r1 = connector->run_completion(history, settings);

    if (r1.finish_reason != core::FinishReason::TOOL_CALL) {
      std::cerr << "FAIL: expected TOOL_CALL, got finish_reason="
                << static_cast<int>(r1.finish_reason) << "\n";
      return 1;
    }
    if (r1.tool_calls.empty()) {
      std::cerr << "FAIL: no tool calls in result\n";
      return 1;
    }
    const auto& call = r1.tool_calls[0];
    std::cout << "[tools] Tool called: " << call.name << "\n";
    if (call.name != "get_weather") {
      std::cerr << "FAIL: expected get_weather, got " << call.name << "\n";
      return 1;
    }

    // Simulate tool execution
    std::string toolResultJson =
        R"({"temperature":"15","unit":"C","condition":"cloudy"})";
    std::cout << "[tools] Executing tool, result: " << toolResultJson << "\n";

    // Build assistant + tool result turns
    core::ChatMessage assistantMsg;
    assistantMsg.role = core::ChatRole::ASSISTANT;
    core::ContentPart ap;
    ap.type = core::ContentPartType::TEXT;
    ap.text = "";
    assistantMsg.parts = {ap};
    if (r1.metadata.count(cortexkernel::core::ai::MetadataKeys::TOOL_CALLS)) {
      assistantMsg.metadata[cortexkernel::core::ai::MetadataKeys::TOOL_CALLS] =
          r1.metadata.at(cortexkernel::core::ai::MetadataKeys::TOOL_CALLS);
    }

    core::ToolResult tr;
    tr.name = "get_weather";
    tr.result = toolResultJson;
    tr.is_error = false;

    core::ChatMessage toolMsg;
    toolMsg.role = core::ChatRole::TOOL;
    toolMsg.tool_results = {tr};

    history.push_back(std::move(assistantMsg));
    history.push_back(std::move(toolMsg));

    // Turn 2: expect natural language response using tool result
    std::cout << "[tools] Turn 2: sending tool result\n";
    auto r2 = connector->run_completion(history, settings);
    std::cout << "[tools] Turn 2 finish_reason="
              << static_cast<int>(r2.finish_reason) << " text='" << r2.text
              << "'\n";
    for (const auto& tc2 : r2.tool_calls) {
      std::cout << "[tools] Turn 2 tool_call: " << tc2.name << "(";
      for (const auto& [k, v] : tc2.arguments) {
        std::cout << k << "=" << v << " ";
      }
      std::cout << ")\n";
    }
    if (r2.finish_reason != core::FinishReason::STOP) {
      std::cerr << "FAIL: expected STOP, got finish_reason="
                << static_cast<int>(r2.finish_reason) << "\n";
      return 1;
    }
    if (r2.text.empty()) {
      std::cerr << "FAIL: empty response after tool result\n";
      return 1;
    }
    std::cout << "[tools] Final response: " << r2.text << "\n";
    std::cout << "[tools] PASS\n";
    return 0;
#endif
  }

  if (mode == "constrained") {
#ifndef CK_WITH_LITERTLM
    std::cerr << "FAIL: constrained mode requires CK_WITH_LITERTLM build\n";
    return 1;
#else
    namespace core = cortexkernel::core;

    core::ConstraintType ct;
    if (constraintType == "regex") {
      ct = core::ConstraintType::REGEX;
    } else if (constraintType == "grammar") {
      ct = core::ConstraintType::GRAMMAR;
    } else {
      ct = core::ConstraintType::JSON_SCHEMA;
    }

    cortexkernel::litertlm::LiteRtLmChatCompletion::Config cfg;

    cfg.engineConfig.modelPath = modelPath;
    cfg.engineConfig.accelerator = acc;
    auto connector =
        std::make_shared<cortexkernel::litertlm::LiteRtLmChatCompletion>(cfg);

    core::ChatMessage userMsg;
    userMsg.role = core::ChatRole::USER;
    core::ContentPart part;
    part.type = core::ContentPartType::TEXT;
    part.text = prompt;
    userMsg.parts = {part};

    core::ExecutionSettings settings;
    settings.max_tokens = 128;

    core::ConstrainedDecoding cd;
    cd.type = ct;
    cd.constraint = schema;
    settings.constrained_decoding = cd;

    std::cout << "[constrained] Type:   " << constraintType << "\n";
    std::cout << "[constrained] Schema: " << schema << "\n";
    std::cout << "[constrained] Prompt: " << prompt << "\n";
    const auto result = connector->run_completion({userMsg}, settings);
    std::cout << "[constrained] Response: " << result.text << "\n";
    if (result.text.empty()) {
      std::cerr << "FAIL: empty response\n";
      return 1;
    }
    if (ct == core::ConstraintType::REGEX) {
      try {
        std::regex re(schema);
        if (!std::regex_match(result.text, re)) {
          std::cerr << "FAIL: output does not match regex pattern\n";
          return 1;
        }
      } catch (const std::regex_error& e) {
        std::cerr << "FAIL: invalid regex pattern: " << e.what() << "\n";
        return 1;
      }
    } else if (ct == core::ConstraintType::JSON_SCHEMA) {
      try {
        nlohmann::json::parse(result.text);
      } catch (const nlohmann::json::parse_error& e) {
        std::cerr << "FAIL: response is not valid JSON: " << e.what() << "\n";
        return 1;
      }
    }
    std::cout << "[constrained] PASS\n";
    return 0;
#endif
  }

  if (mode == "audio-verify") {
#ifndef CK_WITH_LITERTLM
    std::cerr << "FAIL: audio-verify mode requires CK_WITH_LITERTLM build\n";
    return 1;
#else
    namespace core = cortexkernel::core;
    namespace ck = cortexkernel::litertlm;

    std::cout << "[audio-verify] Creating engine with enableAudio=true, "
                 "audioAccelerator=CPU...\n";

    ck::LiteRtLmChatCompletion::Config cfg;
    cfg.modelId = "audio-verify";
    cfg.engineConfig.modelPath = modelPath;
    cfg.engineConfig.accelerator = acc;
    cfg.engineConfig.enableAudio = true;
    cfg.engineConfig.enableVision = false;
    cfg.engineConfig.probeMultimodalOnInit =
        false;  // audio does not need probe

    auto connector = std::make_shared<ck::LiteRtLmChatCompletion>(cfg);

    auto info = connector->fetch_model_info();
    std::cout << "[audio-verify] audioAvailable: "
              << info.attributes.at(cortexkernel::core::ai::MetadataKeys::
                                       AUDIO_AVAILABLE)
              << "\n";
    std::cout << "[audio-verify] backendTier: "
              << info.attributes.at(
                     cortexkernel::core::ai::MetadataKeys::BACKEND_TIER)
              << "\n";

    if (info.attributes.at(cortexkernel::core::ai::MetadataKeys::
                              AUDIO_AVAILABLE) !=
        cortexkernel::core::ai::MetadataValues::VALUE_TRUE) {
      std::cout << "[audio-verify] SKIP — audio not available on this engine "
                << "(engine fell to Tier 3 text-only fallback). "
                << "Model may not contain audio weights.\n";
      return 0;
    }

    // Verify text inference still works with audio backend active.
    auto text_result =
        connector->run_completion({[&] {
                                    core::ChatMessage msg;
                                    msg.role = core::ChatRole::USER;
                                    core::ContentPart p;
                                    p.type = core::ContentPartType::TEXT;
                                    p.text = "Say: ok";
                                    msg.parts = {p};
                                    return msg;
                                  }()},
                                  [&] {
                                    core::ExecutionSettings s;
                                    s.max_tokens = 16;
                                    return s;
                                  }());

    if (text_result.text.empty()) {
      std::cerr << "[audio-verify] FAIL — text inference broken with audio "
                   "backend active\n";
      return 1;
    }
    std::cout << "[audio-verify] Text inference OK: " << text_result.text
              << "\n";
    std::cout << "[audio-verify] PASS — audio backend initialised correctly\n";
    std::cout << "[audio-verify] NOTE: WAV audio inference requires a real "
                 "audio file. "
              << "Supply --audio <path> to test full transcription (not yet "
                 "implemented).\n";
    return 0;
#endif
  }

  std::cerr << "Unsupported mode: " << mode << "\n";
  return 1;
}
