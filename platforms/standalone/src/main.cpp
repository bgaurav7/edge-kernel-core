#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLm.h>
#include <cortexkernel/core/ai/ChatCompletionConnector.h>
#include <cortexkernel/core/ai/TextGenerationConnector.h>
#include <cortexkernel/core/ai/EmbeddingGenerationConnector.h>
#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ChatRole.h>
#include <cortexkernel/core/ai/ContentPartBuilder.h>
#include <cortexkernel/core/ai/ConstrainedDecoding.h>
#include <cortexkernel/core/ai/ConstraintType.h>
#include <cortexkernel/core/ai/ContentPart.h>
#include <cortexkernel/core/ai/ContentPartType.h>
#include <cortexkernel/core/ai/ExecutionSettings.h>
#include <cortexkernel/core/ai/FinishReason.h>
#include <cortexkernel/core/ai/StreamingChunk.h>
#include <cortexkernel/core/ai/StreamingCallback.h>
#include <cortexkernel/core/ai/TokenUsage.h>
#include <cortexkernel/core/ai/ToolChoice.h>
#include <cortexkernel/core/ai/ToolDefinition.h>
#include <cortexkernel/core/ai/ToolCalling.h>
#include <cortexkernel/core/ai/AiAccelerator.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/MetadataValues.h>
#include <memory/version.h>

#include <condition_variable>
#include <cctype>
#include <cxxopts.hpp>
#include <fstream>
#include <iostream>
#include <mutex>
#include <nlohmann/json.hpp>
#include <optional>
#include <regex>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace ai = cortexkernel::core::ai;
using LiteRtLm = ai::litertlm::LiteRtLm;

ai::AiAccelerator parseAccelerator(const std::string& s) {
  if (s == "gpu") return ai::AiAccelerator::GPU;
  if (s == "npu") return ai::AiAccelerator::NPU;
  if (s == "auto") return ai::AiAccelerator::AUTO;
  return ai::AiAccelerator::CPU;
}

ai::ChatMessage makeUserMsg(const std::string& text) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

ai::ChatMessage makeAssistantMsg(const std::string& text) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::ASSISTANT;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

std::vector<int8_t> readFileBytes(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return {};
  return std::vector<int8_t>(std::istreambuf_iterator<char>(f),
                             std::istreambuf_iterator<char>());
}

ai::ChatMessage makeImageQuery(const std::string& imagePath,
                               const std::string& prompt) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  ai::ContentPart textPart;
  textPart.type = ai::ContentPartType::TEXT;
  textPart.text = prompt;
  msg.parts.push_back(textPart);
  msg.parts.push_back(
      ai::ContentPartBuilder::from_image_bytes(readFileBytes(imagePath),
                                               "image/jpeg"));
  return msg;
}

ai::ChatMessage makeAudioQuery(const std::string& audioPath,
                               const std::string& prompt) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  ai::ContentPart textPart;
  textPart.type = ai::ContentPartType::TEXT;
  textPart.text = prompt;
  msg.parts.push_back(textPart);
  msg.parts.push_back(
      ai::ContentPartBuilder::from_audio_bytes(readFileBytes(audioPath),
                                               "audio/wav"));
  return msg;
}

bool responseContainsAny(const std::string& text,
                         const std::vector<std::string>& variants) {
  std::string lower = text;
  for (char& c : lower) c = static_cast<char>(std::tolower(c));
  for (const auto& v : variants) {
    std::string vl = v;
    for (char& c : vl) c = static_cast<char>(std::tolower(c));
    if (!vl.empty() && lower.find(vl) != std::string::npos) return true;
  }
  return false;
}

bool visionStripped(const ai::InferenceResult& r) {
  using ai::MetadataKeys;
  if (r.metadata.count(MetadataKeys::STRIPPED_VISION_TURNS) > 0) return true;
  if (r.metadata.count(MetadataKeys::ERROR) > 0) {
    const auto& err = r.metadata.at(MetadataKeys::ERROR);
    if (err.find("vision") != std::string::npos ||
        err.find("Failed to invoke the compiled model") != std::string::npos) {
      return true;
    }
  }
  return false;
}

bool audioStripped(const ai::InferenceResult& r) {
  using ai::MetadataKeys;
  if (r.metadata.count(MetadataKeys::STRIPPED_AUDIO_TURNS) > 0) return true;
  if (r.metadata.count(MetadataKeys::MODALITIES_STRIPPED) > 0) {
    const auto& stripped = r.metadata.at(MetadataKeys::MODALITIES_STRIPPED);
    if (stripped.find("audio") != std::string::npos) return true;
  }
  return false;
}

// Multimodal verify uses CPU text + CPU vision/audio — matches
// LiteRtLmBackendCompatibilityTest on hosts where GPU dylibs are absent.
void applyMultimodalVerifySettings(ai::AiSettings& s) {
  s.accelerator = ai::AiAccelerator::CPU;
  s.vision_accelerator = ai::AiAccelerator::CPU;
  s.audio_accelerator = ai::AiAccelerator::CPU;
  s.allow_fallback = false;
  s.allow_modality_fallback = true;
  s.probe_multimodal_on_init = false;
}

}  // namespace

int main(int argc, char* argv[]) {
  cxxopts::Options options(*argv, "CortexKernel LiteRtLm smoke utility");
  std::string mode = "chat";
  std::string modelPath =
      "third_party/models/gemma-4-e2b/gemma-4-E2B-it.litertlm";
  std::string fixturesDir = "samples/shared/datasets/fixtures";
  std::string prompt = "What is 2 + 2? Answer in one word.";
  std::string accelerator = "auto";
  std::string constraintType = "json-schema";
  std::string schema =
      R"({"type":"object","properties":{"answer":{"type":"integer"}},"required":["answer"]})";

  // clang-format off
  options.add_options()
    ("h,help", "Show help")
    ("v,version", "Print the current version number")
    ("mode", "Mode: chat|generate|embed|stream|tools|constrained|text-verify|vision-verify|audio-verify|multimodal-verify", cxxopts::value(mode)->default_value("chat"))
    ("model-path", "Path to .litertlm model file", cxxopts::value(modelPath)->default_value(modelPath))
    ("fixtures-dir", "Path to shared fixture root (images/, audio/)", cxxopts::value(fixturesDir)->default_value(fixturesDir))
    ("accelerator", "LiteRT backend: cpu|gpu|npu|auto", cxxopts::value(accelerator)->default_value("auto"))
    ("prompt", "Prompt/text for generate/embed/constrained modes", cxxopts::value(prompt)->default_value(prompt))
    ("constraint-type", "Constraint type for --mode constrained: json-schema|regex|grammar", cxxopts::value(constraintType)->default_value("json-schema"))
    ("schema", "Constraint string for --mode constrained", cxxopts::value(schema)->default_value(schema))
  ;
  // clang-format on

  auto result = options.parse(argc, argv);

  if (result["help"].as<bool>()) {
    std::cout << options.help() << std::endl;
    return 0;
  }
  if (result["version"].as<bool>()) {
    std::cout << "CortexKernel, version " << CORTEXKERNEL_VERSION
              << std::endl;
    return 0;
  }

  const auto acc = parseAccelerator(accelerator);

  ai::AiSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = acc;
  settings.allow_fallback = true;

  if (mode == "chat") {
    auto connector = LiteRtLm::make_chat_completion(modelPath, settings);
    if (!connector) {
      std::cerr << "FAIL: could not create chat connector\n";
      return 1;
    }

    ai::ExecutionSettings exec;
    exec.max_tokens = 64;

    const std::string turn1 = "My name is Alex.";
    std::cout << "[chat] Turn 1: \"" << turn1 << "\"\n";
    auto r1 = connector->run_completion({makeUserMsg(turn1)}, exec);
    if (r1.text.empty()) {
      std::cerr << "FAIL: empty response on turn 1\n";
      return 1;
    }
    std::cout << "[chat] Response 1: " << r1.text << "\n";

    const std::string turn2 = "What is my name?";
    std::cout << "[chat] Turn 2: \"" << turn2 << "\"\n";
    auto r2 = connector->run_completion(
        {makeUserMsg(turn1), makeAssistantMsg(r1.text), makeUserMsg(turn2)},
        exec);
    if (r2.text.empty()) {
      std::cerr << "FAIL: empty response on turn 2\n";
      return 1;
    }
    std::cout << "[chat] Response 2: " << r2.text << "\n";
    if (r2.text.find("Alex") == std::string::npos) {
      std::cerr << "FAIL: turn 2 response does not contain \"Alex\"\n";
      return 1;
    }

    const std::string turn3 = "Say my name one more time.";
    std::cout << "[chat] Turn 3: \"" << turn3 << "\"\n";
    auto r3 = connector->run_completion(
        {makeUserMsg(turn1), makeAssistantMsg(r1.text), makeUserMsg(turn2),
         makeAssistantMsg(r2.text), makeUserMsg(turn3)},
        exec);
    if (r3.text.empty()) {
      std::cerr << "FAIL: empty response on turn 3\n";
      return 1;
    }
    std::cout << "[chat] Response 3: " << r3.text << "\n";
    if (r3.text.find("Alex") == std::string::npos) {
      std::cerr << "FAIL: turn 3 response does not contain \"Alex\"\n";
      return 1;
    }

    std::cout << "[chat] PASS\n";
    return 0;
  }

  if (mode == "generate") {
    auto connector = LiteRtLm::make_text_generation(modelPath, settings);
    if (!connector) {
      std::cerr << "FAIL: could not create text-generation connector\n";
      return 1;
    }
    ai::ExecutionSettings exec;
    const auto res = connector->run_generation(prompt, exec);
    if (res.text.empty()) {
      std::cerr << "FAIL: empty response\n";
      return 1;
    }
    std::cout << "Response: " << res.text << "\nPASS\n";
    return 0;
  }

  if (mode == "embed") {
    auto connector = LiteRtLm::make_embedding(modelPath, settings);
    if (!connector) {
      std::cerr << "FAIL: could not create embedding connector\n";
      return 1;
    }
    const auto vector = connector->generate_embedding(prompt);
    if (vector.empty()) {
      std::cerr << "FAIL: empty embedding\n";
      return 1;
    }
    std::cout << "Embedding size: " << vector.size() << "\nPASS\n";
    return 0;
  }

  if (mode == "stream") {
    auto connector = LiteRtLm::make_chat_completion(modelPath, settings);
    if (!connector) {
      std::cerr << "FAIL: could not create chat connector\n";
      return 1;
    }

    const std::vector<ai::ChatMessage> history{makeUserMsg(prompt)};
    ai::ExecutionSettings exec;
    exec.max_tokens = 128;

    std::cout << "[stream] Blocking: ";
    const auto blocking = connector->run_completion(history, exec);
    if (blocking.text.empty()) {
      std::cerr << "FAIL: blocking result empty\n";
      return 1;
    }
    std::cout << blocking.text << "\n";

    std::string accumulated;
    int chunk_count = 0;
    bool stream_ok = false;
    std::mutex mtx;
    std::condition_variable cv;
    bool done = false;

    class StreamListener : public ai::StreamingCallback {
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
      void on_chunk(const ai::StreamingChunk& chunk) override {
        std::cout << chunk.text << std::flush;
        acc += chunk.text;
        ++count;
      }
      void on_complete(const std::optional<ai::TokenUsage>&) override {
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
        history, exec,
        std::make_shared<StreamListener>(accumulated, chunk_count, stream_ok,
                                         mtx, cv, done));
    {
      std::unique_lock<std::mutex> lock(mtx);
      cv.wait_for(lock, std::chrono::seconds(120), [&done] { return done; });
    }

    if (!stream_ok || chunk_count < 1) {
      std::cerr << "FAIL: streaming did not complete successfully\n";
      return 1;
    }
    std::cout << "[stream] Chunks: " << chunk_count
              << "\n[stream] Match: " << (accumulated == blocking.text ? "YES" : "NO")
              << "\n[stream] PASS\n";
    return 0;
  }

  if (mode == "tools") {
    auto connector = LiteRtLm::make_chat_completion(modelPath, settings);
    if (!connector) {
      std::cerr << "FAIL: could not create chat connector\n";
      return 1;
    }

    ai::ToolParameter locParam;
    locParam.name = "location";
    locParam.description = "City name, e.g. London";
    locParam.type = ai::ToolParameterType::STRING;
    locParam.required = true;

    ai::ToolDefinition weatherTool;
    weatherTool.name = "get_weather";
    weatherTool.description = "Returns current weather for a city.";
    weatherTool.parameters = {locParam};

    ai::ExecutionSettings exec;
    exec.tools = {weatherTool};
    exec.max_tokens = 128;

    auto history = std::vector<ai::ChatMessage>{
        makeUserMsg("What is the weather in London?")};
    auto r1 = connector->run_completion(history, exec);

    if (r1.finish_reason != ai::FinishReason::TOOL_CALL) {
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

    std::string toolResultJson =
        R"({"temperature":"15","unit":"C","condition":"cloudy"})";

    history.push_back(ai::ToolCalling::assistant_message_from_tool_call(r1));

    ai::ToolResult tr;
    tr.name = "get_weather";
    tr.result = toolResultJson;
    tr.is_error = false;

    auto r2 = connector->submit_tool_result(tr, exec);
    if (r2.finish_reason != ai::FinishReason::STOP || r2.text.empty()) {
      std::cerr << "FAIL: unexpected result after tool\n";
      return 1;
    }
    std::cout << "[tools] Final: " << r2.text << "\n[tools] PASS\n";
    return 0;
  }

  if (mode == "constrained") {
    ai::ConstraintType ct;
    if (constraintType == "regex") ct = ai::ConstraintType::REGEX;
    else if (constraintType == "grammar") ct = ai::ConstraintType::GRAMMAR;
    else ct = ai::ConstraintType::JSON_SCHEMA;

    auto connector = LiteRtLm::make_chat_completion(modelPath, settings);
    if (!connector) {
      std::cerr << "FAIL: could not create chat connector\n";
      return 1;
    }

    ai::ExecutionSettings exec;
    exec.max_tokens = 128;
    ai::ConstrainedDecoding cd;
    cd.type = ct;
    cd.constraint = schema;
    exec.constrained_decoding = cd;

    const auto res = connector->run_completion({makeUserMsg(prompt)}, exec);
    std::cout << "[constrained] Response: " << res.text << "\n";
    if (res.text.empty()) {
      std::cerr << "FAIL: empty response\n";
      return 1;
    }
    if (ct == ai::ConstraintType::JSON_SCHEMA) {
      try {
        nlohmann::json::parse(res.text);
      } catch (const nlohmann::json::parse_error& e) {
        std::cerr << "FAIL: not valid JSON: " << e.what() << "\n";
        return 1;
      }
    }
    std::cout << "[constrained] PASS\n";
    return 0;
  }

  if (mode == "audio-verify") {
    ai::AiSettings audio_settings = settings;
    applyMultimodalVerifySettings(audio_settings);
    audio_settings.enable_audio = true;
    audio_settings.enable_vision = false;

    auto connector = LiteRtLm::make_chat_completion(modelPath, audio_settings);
    if (!connector) {
      std::cerr << "FAIL: could not create chat connector\n";
      return 1;
    }

    auto info = connector->fetch_model_info();
    const auto& attrs = info.attributes;
    std::cout << "[audio-verify] audioAvailable: "
              << attrs.at(ai::MetadataKeys::AUDIO_AVAILABLE) << "\n";

    if (attrs.at(ai::MetadataKeys::AUDIO_AVAILABLE) !=
        ai::MetadataValues::VALUE_TRUE) {
      std::cout << "[audio-verify] SKIP — audio not available on this engine\n";
      return 0;
    }

    const std::string audioPath = fixturesDir + "/audio/sample_audio.wav";
    if (readFileBytes(audioPath).empty()) {
      std::cerr << "FAIL: fixture not found: " << audioPath << "\n";
      return 1;
    }

    ai::ExecutionSettings exec;
    exec.max_tokens = 32;
    auto result = connector->run_completion(
        {makeAudioQuery(audioPath, "Transcribe this audio clip.")}, exec);
    if (audioStripped(result)) {
      std::cerr << "[audio-verify] FAIL — audio stripped at runtime\n";
      return 1;
    }
    if (result.text.empty()) {
      std::cerr << "[audio-verify] FAIL — empty response\n";
      return 1;
    }
    std::cout << "[audio-verify] Response: " << result.text << "\n";
    if (!responseContainsAny(result.text, {"yes", "ye", "yeh"})) {
      std::cerr << "[audio-verify] FAIL — expected transcription containing 'yes'\n";
      return 1;
    }
    std::cout << "[audio-verify] PASS\n";
    return 0;
  }

  if (mode == "text-verify") {
    auto connector = LiteRtLm::make_chat_completion(modelPath, settings);
    if (!connector) {
      std::cerr << "FAIL: could not create chat connector\n";
      return 1;
    }
    ai::ExecutionSettings exec;
    exec.max_tokens = 16;
    const std::string query =
        "What is the capital city of Japan? Answer in one word.";
    auto result = connector->run_completion({makeUserMsg(query)}, exec);
    if (result.text.empty()) {
      std::cerr << "[text-verify] FAIL — empty response\n";
      return 1;
    }
    std::cout << "[text-verify] Response: " << result.text << "\n";
    if (!responseContainsAny(result.text, {"tokyo", "Tokyo"})) {
      std::cerr << "[text-verify] FAIL — expected 'Tokyo'\n";
      return 1;
    }
    std::cout << "[text-verify] PASS\n";
    return 0;
  }

  if (mode == "vision-verify") {
    ai::AiSettings vision_settings = settings;
    applyMultimodalVerifySettings(vision_settings);
    vision_settings.enable_vision = true;
    vision_settings.enable_audio = false;

    auto connector = LiteRtLm::make_chat_completion(modelPath, vision_settings);
    if (!connector) {
      std::cerr << "FAIL: could not create chat connector\n";
      return 1;
    }

    auto info = connector->fetch_model_info();
    const auto& attrs = info.attributes;
    std::cout << "[vision-verify] visionAvailable: "
              << attrs.at(ai::MetadataKeys::VISION_AVAILABLE) << "\n";

    if (attrs.at(ai::MetadataKeys::VISION_AVAILABLE) !=
        ai::MetadataValues::VALUE_TRUE) {
      std::cout << "[vision-verify] SKIP — vision not available on this engine\n";
      return 0;
    }

    const std::string imagePath = fixturesDir + "/images/sample_image.jpg";
    if (readFileBytes(imagePath).empty()) {
      std::cerr << "FAIL: fixture not found: " << imagePath << "\n";
      return 1;
    }

    ai::ExecutionSettings exec;
    exec.max_tokens = 64;
    auto result = connector->run_completion(
        {makeImageQuery(imagePath, "What shape is in this image?")}, exec);
    if (visionStripped(result)) {
      std::cerr << "[vision-verify] FAIL — vision stripped at runtime\n";
      return 1;
    }
    if (result.text.empty()) {
      std::cerr << "[vision-verify] FAIL — empty response\n";
      return 1;
    }
    std::cout << "[vision-verify] Response: " << result.text << "\n";
    if (!responseContainsAny(result.text,
                             {"circle", "red", "round", "shape"})) {
      std::cerr << "[vision-verify] FAIL — response does not describe the image\n";
      return 1;
    }
    std::cout << "[vision-verify] PASS\n";
    return 0;
  }

  if (mode == "multimodal-verify") {
    int failures = 0;
    auto run_text = [&]() {
      auto connector = LiteRtLm::make_chat_completion(modelPath, settings);
      if (!connector) return 1;
      ai::ExecutionSettings exec;
      exec.max_tokens = 16;
      auto result = connector->run_completion(
          {makeUserMsg("What is the capital city of Japan? Answer in one word.")},
          exec);
      if (result.text.empty() ||
          !responseContainsAny(result.text, {"tokyo", "Tokyo"})) {
        std::cerr << "[text-verify] FAIL: " << result.text << "\n";
        return 1;
      }
      std::cout << "[text-verify] PASS: " << result.text << "\n";
      return 0;
    };
    auto run_vision = [&]() {
      ai::AiSettings vs = settings;
      applyMultimodalVerifySettings(vs);
      vs.enable_vision = true;
      vs.enable_audio = false;
      auto connector = LiteRtLm::make_chat_completion(modelPath, vs);
      if (!connector) return 1;
      const std::string imagePath = fixturesDir + "/images/sample_image.jpg";
      if (readFileBytes(imagePath).empty()) {
        std::cerr << "FAIL: fixture not found: " << imagePath << "\n";
        return 1;
      }
      ai::ExecutionSettings exec;
      exec.max_tokens = 64;
      auto result = connector->run_completion(
          {makeImageQuery(imagePath, "What shape is in this image?")}, exec);
      if (visionStripped(result)) {
        std::cerr << "[vision-verify] FAIL — vision stripped at runtime\n";
        return 1;
      }
      if (result.text.empty() ||
          !responseContainsAny(result.text, {"circle", "red", "round", "shape"})) {
        std::cerr << "[vision-verify] FAIL: " << result.text << "\n";
        return 1;
      }
      std::cout << "[vision-verify] PASS: " << result.text << "\n";
      return 0;
    };
    auto run_audio = [&]() {
      ai::AiSettings as = settings;
      applyMultimodalVerifySettings(as);
      as.enable_audio = true;
      as.enable_vision = false;
      auto connector = LiteRtLm::make_chat_completion(modelPath, as);
      if (!connector) return 1;
      const std::string audioPath = fixturesDir + "/audio/sample_audio.wav";
      if (readFileBytes(audioPath).empty()) {
        std::cerr << "FAIL: fixture not found: " << audioPath << "\n";
        return 1;
      }
      ai::ExecutionSettings exec;
      exec.max_tokens = 32;
      auto result = connector->run_completion(
          {makeAudioQuery(audioPath, "Transcribe this audio clip.")}, exec);
      if (audioStripped(result)) {
        std::cerr << "[audio-verify] FAIL — audio stripped at runtime\n";
        return 1;
      }
      if (result.text.empty() ||
          !responseContainsAny(result.text, {"yes", "ye", "yeh"})) {
        std::cerr << "[audio-verify] FAIL: " << result.text << "\n";
        return 1;
      }
      std::cout << "[audio-verify] PASS: " << result.text << "\n";
      return 0;
    };
    if (run_text() != 0) ++failures;
    if (run_vision() != 0) ++failures;
    if (run_audio() != 0) ++failures;
    if (failures > 0) {
      std::cerr << "FAIL: " << failures << " modality check(s) failed\n";
      return 1;
    }
    std::cout << "[multimodal-verify] PASS (text + vision + audio)\n";
    return 0;
  }

  std::cerr << "Unsupported mode: " << mode << "\n";
  return 1;
}
