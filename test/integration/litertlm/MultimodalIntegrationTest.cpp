#include <doctest/doctest.h>
#include "testutil/ModelGuard.h"

#include "LiteRtLmEngineConfig.h"
#include "LiteRtLmChatCompletion.h"

#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>
#include <com/cortexswarm/cortexkernel/core/FinishReason.h>
#include <com/cortexswarm/cortexkernel/core/StreamingListener.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <fstream>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_lm = cortexkernel::litertlm;
namespace lm_idl = com::cortexswarm::cortexkernel::ai::litertlm;

namespace {

static std::string envOrEmpty(const char* name) {
  const char* p = std::getenv(name);
  return p ? p : "";
}

static std::string modelPath() { return envOrEmpty("LITERT_MODEL_PATH"); }
static std::string imagePath() { return envOrEmpty("LITERT_IMAGE_PATH"); }
static std::string audioPath() { return envOrEmpty("LITERT_AUDIO_PATH"); }

static std::vector<int8_t> readFileBytes(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return {};
  return std::vector<int8_t>(std::istreambuf_iterator<char>(f),
                              std::istreambuf_iterator<char>());
}

static std::shared_ptr<ck_lm::LiteRtLmChatCompletion> makeConnector(
    bool vision, bool audio) {
  ck_lm::EngineConfig cfg;
  cfg.modelPath = modelPath();
  cfg.accelerator = lm_idl::LiteRtLmAccelerator::CPU;
  cfg.enableVision = vision;
  cfg.enableAudio = audio;
  cfg.visionAccelerator = lm_idl::LiteRtLmAccelerator::GPU;
  cfg.audioAccelerator = lm_idl::LiteRtLmAccelerator::CPU;
  cfg.allowFallback = true;
  ck_lm::LiteRtLmChatCompletion::Config connCfg;
  connCfg.modelId = cfg.modelPath;
  connCfg.engineConfig = cfg;
  return std::make_shared<ck_lm::LiteRtLmChatCompletion>(connCfg);
}

static ck_core::ChatMessage makeUserMsgWithImagePath(
    const std::string& prompt, const std::string& path) {
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::USER;
  ck_core::ContentPart text;
  text.type = ck_core::ContentPartType::TEXT;
  text.text = prompt;
  ck_core::ContentPart img;
  img.type = ck_core::ContentPartType::IMAGE;
  img.image_url = path;
  msg.parts = {text, img};
  return msg;
}

static ck_core::ChatMessage makeUserMsgWithImageBlob(
    const std::string& prompt, const std::vector<int8_t>& bytes) {
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::USER;
  ck_core::ContentPart text;
  text.type = ck_core::ContentPartType::TEXT;
  text.text = prompt;
  ck_core::ContentPart img;
  img.type = ck_core::ContentPartType::IMAGE;
  img.image_bytes = bytes;
  msg.parts = {text, img};
  return msg;
}

static ck_core::ChatMessage makeUserMsgWithAudioPath(
    const std::string& prompt, const std::string& path) {
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::USER;
  ck_core::ContentPart text;
  text.type = ck_core::ContentPartType::TEXT;
  text.text = prompt;
  ck_core::ContentPart aud;
  aud.type = ck_core::ContentPartType::AUDIO;
  aud.audio_url = path;
  msg.parts = {text, aud};
  return msg;
}

static ck_core::ExecutionSettings defaultSettings(int maxTokens = 256) {
  ck_core::ExecutionSettings s;
  s.max_tokens = maxTokens;
  return s;
}

class LambdaListener final : public ck_core::StreamingListener {
 public:
  explicit LambdaListener(std::function<void(const std::string&)> onChunk,
                           std::function<void()> onComplete,
                           std::function<void(const std::string&)> onError)
      : onChunk_(std::move(onChunk)),
        onComplete_(std::move(onComplete)),
        onError_(std::move(onError)) {}

  void on_chunk(const ck_core::StreamChunk& chunk) override {
    onChunk_(chunk.text);
  }
  void on_complete(const std::optional<ck_core::TokenUsage>&) override {
    onComplete_();
  }
  void on_error(const std::string& msg) override { onError_(msg); }

 private:
  std::function<void(const std::string&)> onChunk_;
  std::function<void()> onComplete_;
  std::function<void(const std::string&)> onError_;
};

}  // namespace

TEST_SUITE("LiteRtLmChatCompletion multimodal [integration]") {

  // ─── Image from path ───────────────────────────────────────────────────────

  TEST_CASE("image from path — non-empty response") {
    SKIP_IF_NO_MODEL();
    SKIP_IF_NO_IMAGE();
    auto c = makeConnector(true, false);
    auto r = c->run_completion(
        {makeUserMsgWithImagePath("What do you see in this image?", imagePath())},
        defaultSettings());
    CHECK(!r.text.empty());
    CHECK(r.finish_reason == ck_core::FinishReason::STOP);
  }

  // ─── Image from blob ───────────────────────────────────────────────────────

  TEST_CASE("image from blob — non-empty response") {
    SKIP_IF_NO_MODEL();
    SKIP_IF_NO_IMAGE();
    auto bytes = readFileBytes(imagePath());
    REQUIRE(!bytes.empty());
    auto c = makeConnector(true, false);
    auto r = c->run_completion(
        {makeUserMsgWithImageBlob("Describe this image:", bytes)},
        defaultSettings());
    CHECK(!r.text.empty());
    CHECK(r.finish_reason == ck_core::FinishReason::STOP);
  }

  // ─── Multiple images in one message ────────────────────────────────────────

  TEST_CASE("multiple images in one message — no crash") {
    SKIP_IF_NO_MODEL();
    SKIP_IF_NO_IMAGE();
    ck_core::ChatMessage msg;
    msg.role = ck_core::ChatRole::USER;
    ck_core::ContentPart text;
    text.type = ck_core::ContentPartType::TEXT;
    text.text = "Compare these two images:";
    ck_core::ContentPart img1;
    img1.type = ck_core::ContentPartType::IMAGE;
    img1.image_url = imagePath();
    ck_core::ContentPart img2 = img1;
    msg.parts = {text, img1, img2};
    auto c = makeConnector(true, false);
    auto r = c->run_completion({msg}, defaultSettings());
    CHECK(!r.text.empty());
  }

  // ─── Streaming with image ──────────────────────────────────────────────────

  TEST_CASE("streaming with image — chunks arrive") {
    SKIP_IF_NO_MODEL();
    SKIP_IF_NO_IMAGE();
    std::string accumulated;
    std::atomic<int> chunkCount{0};
    std::mutex mtx;
    std::condition_variable cv;
    bool done = false;

    auto c = makeConnector(true, false);
    c->run_completion_streaming(
        {makeUserMsgWithImagePath("Describe this image:", imagePath())},
        defaultSettings(),
        std::make_shared<LambdaListener>(
            [&](const std::string& text) {
              accumulated += text;
              chunkCount++;
            },
            [&]() {
              std::lock_guard<std::mutex> lock(mtx);
              done = true;
              cv.notify_one();
            },
            [&](const std::string&) {
              std::lock_guard<std::mutex> lock(mtx);
              done = true;
              cv.notify_one();
            }));

    std::unique_lock<std::mutex> lock(mtx);
    cv.wait_for(lock, std::chrono::seconds(120), [&] { return done; });
    CHECK(chunkCount.load() >= 1);
    CHECK(!accumulated.empty());
  }

  // ─── Validation: image without enableVision ────────────────────────────────

  TEST_CASE("IMAGE in history, enableVision=false → clear error") {
    SKIP_IF_NO_MODEL();
    SKIP_IF_NO_IMAGE();
    auto c = makeConnector(false, false);
    auto r = c->run_completion(
        {makeUserMsgWithImagePath("Describe:", imagePath())},
        defaultSettings());
    CHECK(r.finish_reason == ck_core::FinishReason::OTHER);
    REQUIRE(r.metadata.count("error") > 0);
    CHECK(r.metadata.at("error").find("enableVision") != std::string::npos);
  }

  // ─── Validation: audio without enableAudio ─────────────────────────────────

  TEST_CASE("AUDIO in history, enableAudio=false → audio stripped, inference proceeds") {
    SKIP_IF_NO_MODEL();
    auto c = makeConnector(false, false);
    ck_core::ChatMessage msg;
    msg.role = ck_core::ChatRole::USER;
    ck_core::ContentPart aud;
    aud.type = ck_core::ContentPartType::AUDIO;
    aud.audio_url = "/dummy/audio.wav";
    msg.parts = {aud};
    auto r = c->run_completion({msg}, defaultSettings());
    // Audio part stripped before inference — metadata records removal.
    REQUIRE(r.metadata.count("strippedAudioTurns") > 0);
    CHECK(r.metadata.at("strippedAudioTurns") == "1");
    // No "enableAudio" hard-error: strip-and-continue, not hard-fail.
    CHECK(r.metadata.count("error") == 0);
  }

  // ─── Audio from path ───────────────────────────────────────────────────────

  TEST_CASE("audio from path — non-empty response") {
    SKIP_IF_NO_MODEL();
    SKIP_IF_NO_AUDIO();
    auto c = makeConnector(false, true);
    auto r = c->run_completion(
        {makeUserMsgWithAudioPath("Transcribe this audio:", audioPath())},
        defaultSettings());
    CHECK(!r.text.empty());
    CHECK(r.finish_reason == ck_core::FinishReason::STOP);
  }

  // ─── fetchModelInfo reflects flags ─────────────────────────────────────────

  TEST_CASE("fetchModelInfo reflects enableVision=true") {
    SKIP_IF_NO_MODEL();
    auto c = makeConnector(true, false);
    auto info = c->fetch_model_info();
    CHECK(info.attributes.at("supports_vision") == "true");
    CHECK(info.attributes.at("multimodal") == "true");
    CHECK(info.attributes.at("supports_audio") == "false");
  }

  TEST_CASE("fetchModelInfo reflects enableVision=false enableAudio=false") {
    SKIP_IF_NO_MODEL();
    auto c = makeConnector(false, false);
    auto info = c->fetch_model_info();
    CHECK(info.attributes.at("supports_vision") == "false");
    CHECK(info.attributes.at("supports_audio") == "false");
    CHECK(info.attributes.at("multimodal") == "false");
  }
}
