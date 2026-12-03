#include <doctest/doctest.h>
#include <edgekernel/core/ai/ChatMessage.h>
#include <edgekernel/core/ai/ContentPartBuilder.h>
#include <edgekernel/core/ai/ErrorMessages.h>
#include <edgekernel/core/ai/ExecutionSettings.h>
#include <edgekernel/core/ai/FinishReason.h>
#include <edgekernel/core/ai/MetadataKeys.h>
#include <edgekernel/core/ai/MetadataValues.h>
#include <edgekernel/core/ai/StreamingCallback.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <fstream>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEngineConfig.h"
#include "testutil/ConnectorTestFixture.h"
#include "testutil/MediaContentParts.h"
#include "testutil/ModelGuard.h"

namespace litertlm = ::edgekernel::litertlm;
namespace lm_idl = ::edgekernel::core::ai;

namespace {

namespace ai = ::edgekernel::core::ai;

static std::string envOrEmpty(const char* name) {
  const char* p = std::getenv(name);
  return p ? p : "";
}

static std::string modelPath() { return envOrEmpty("LITERT_MODEL_PATH"); }
static std::string imagePath() { return envOrEmpty("LITERT_IMAGE_PATH"); }
static std::string audioPath() { return envOrEmpty("LITERT_AUDIO_PATH"); }

static std::shared_ptr<litertlm::LiteRtLmChatCompletion> makeConnector(
    bool vision, bool audio) {
  ai::AiSettings settings;
  settings.model_path = modelPath();
  settings.accelerator = ai::AiAccelerator::CPU;
  settings.enable_vision = vision;
  settings.enable_audio = audio;
  settings.vision_accelerator = ai::AiAccelerator::GPU;
  settings.audio_accelerator = ai::AiAccelerator::CPU;
  settings.allow_fallback = true;
  return TestUtil::makeChatConnector(TestUtil::testModelId(), modelPath(),
                                     settings);
}

static ai::ChatMessage makeUserMsgWithImagePath(const std::string& prompt,
                                                const std::string& path) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  msg.parts = {
      ai::ContentPartBuilder::from_text(prompt),
      TestUtil::imagePartFromFile(path),
  };
  return msg;
}

static ai::ChatMessage makeUserMsgWithImageBlob(
    const std::string& prompt, const std::vector<int8_t>& bytes) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  msg.parts = {
      ai::ContentPartBuilder::from_text(prompt),
      ai::ContentPartBuilder::from_image_bytes(bytes, "image/jpeg"),
  };
  return msg;
}

static ai::ChatMessage makeUserMsgWithAudioPath(const std::string& prompt,
                                                const std::string& path) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  msg.parts = {
      ai::ContentPartBuilder::from_text(prompt),
      TestUtil::audioPartFromFile(path),
  };
  return msg;
}

static ai::ExecutionSettings defaultSettings(int maxTokens = 256) {
  ai::ExecutionSettings s;
  s.max_tokens = maxTokens;
  return s;
}

class LambdaListener final : public ai::StreamingCallback {
 public:
  explicit LambdaListener(std::function<void(const std::string&)> onChunk,
                          std::function<void()> onComplete,
                          std::function<void(const std::string&)> onError)
      : onChunk_(std::move(onChunk)),
        onComplete_(std::move(onComplete)),
        onError_(std::move(onError)) {}

  void on_chunk(const ai::StreamingChunk& chunk) override {
    onChunk_(chunk.text);
  }
  void on_complete(const std::optional<ai::TokenUsage>&) override {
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
    auto r =
        c->run_completion({makeUserMsgWithImagePath(
                              "What do you see in this image?", imagePath())},
                          defaultSettings());
    CHECK(!r.text.empty());
    CHECK(r.finish_reason == ai::FinishReason::STOP);
  }

  // ─── Image from blob ───────────────────────────────────────────────────────

  TEST_CASE("image from blob — non-empty response") {
    SKIP_IF_NO_MODEL();
    SKIP_IF_NO_IMAGE();
    auto bytes = TestUtil::readFileBytes(imagePath());
    REQUIRE(!bytes.empty());
    auto c = makeConnector(true, false);
    auto r = c->run_completion(
        {makeUserMsgWithImageBlob("Describe this image:", bytes)},
        defaultSettings());
    CHECK(!r.text.empty());
    CHECK(r.finish_reason == ai::FinishReason::STOP);
  }

  // ─── Multiple images in one message ────────────────────────────────────────

  TEST_CASE("multiple images in one message — no crash") {
    SKIP_IF_NO_MODEL();
    SKIP_IF_NO_IMAGE();
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::USER;
    ai::ContentPart text;
    text.type = ai::ContentPartType::TEXT;
    text.text = "Compare these two images:";
    const auto img = TestUtil::imagePartFromFile(imagePath());
    msg.parts = {text, img, img};
    auto c = makeConnector(true, false);
    auto r = c->run_completion({msg}, defaultSettings());
    // Each image costs 256 tokens; two exceed this model's compiled KV window,
    // which the budget guard rejects (running them would crash). A model with a
    // larger window answers instead. Either is correct, a crash is not.
    const bool rejected_by_budget =
        r.metadata.count(ai::MetadataKeys::ERROR) > 0 &&
        r.metadata.at(ai::MetadataKeys::ERROR) ==
            ai::ErrorMessages::KV_CACHE_BUDGET_EXCEEDED;
    CHECK((!r.text.empty() || rejected_by_budget));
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

  // The runtime strips an image the engine cannot use and answers the text;
  // it reports an error only when nothing is left (see the next case).
  TEST_CASE(
      "IMAGE in history, enableVision=false → image stripped, text answered") {
    SKIP_IF_NO_MODEL();
    SKIP_IF_NO_IMAGE();
    auto c = makeConnector(false, false);
    auto r =
        c->run_completion({makeUserMsgWithImagePath("Describe:", imagePath())},
                          defaultSettings());
    CHECK(r.finish_reason != ai::FinishReason::OTHER);
    CHECK(r.metadata.count(ai::MetadataKeys::STRIPPED_VISION_TURNS) > 0);
  }

  TEST_CASE("only an IMAGE, enableVision=false → clear error") {
    SKIP_IF_NO_MODEL();
    SKIP_IF_NO_IMAGE();
    auto c = makeConnector(false, false);
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::USER;
    msg.parts = {TestUtil::imagePartFromFile(imagePath())};
    auto r = c->run_completion({msg}, defaultSettings());
    CHECK(r.finish_reason == ai::FinishReason::OTHER);
    CHECK(r.metadata.count(ai::MetadataKeys::ERROR) > 0);
  }

  // ─── Validation: audio without enableAudio ─────────────────────────────────

  TEST_CASE(
      "AUDIO in history, enableAudio=false → audio stripped, inference "
      "proceeds") {
    SKIP_IF_NO_MODEL();
    auto c = makeConnector(false, false);
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::USER;
    ai::ContentPart aud;
    aud.type = ai::ContentPartType::AUDIO;
    aud.data = "/dummy/audio.wav";
    aud.mime_type = "audio/wav";
    msg.parts = {aud};
    auto r = c->run_completion({msg}, defaultSettings());
    // Audio part stripped before inference — metadata records removal.
    REQUIRE(r.metadata.count(ai::MetadataKeys::STRIPPED_AUDIO_TURNS) > 0);
    CHECK(r.metadata.at(ai::MetadataKeys::STRIPPED_AUDIO_TURNS) == "1");
    // No "enableAudio" hard-error: strip-and-continue, not hard-fail.
    CHECK(r.metadata.count(ai::MetadataKeys::ERROR) == 0);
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
    CHECK(r.finish_reason == ai::FinishReason::STOP);
  }

  // ─── fetchModelInfo reflects flags ─────────────────────────────────────────

  TEST_CASE("fetchModelInfo reflects enableVision=true") {
    SKIP_IF_NO_MODEL();
    auto c = makeConnector(true, false);
    auto info = c->fetch_model_info();
    CHECK(info.attributes.at(ai::MetadataKeys::SUPPORTS_VISION) ==
          ai::MetadataValues::VALUE_TRUE);
    CHECK(info.attributes.at(ai::MetadataKeys::MULTIMODAL) ==
          ai::MetadataValues::VALUE_TRUE);
    CHECK(info.attributes.at(ai::MetadataKeys::SUPPORTS_AUDIO) ==
          ai::MetadataValues::VALUE_FALSE);
  }

  TEST_CASE("fetchModelInfo reflects enableVision=false enableAudio=false") {
    SKIP_IF_NO_MODEL();
    auto c = makeConnector(false, false);
    auto info = c->fetch_model_info();
    CHECK(info.attributes.at(ai::MetadataKeys::SUPPORTS_VISION) ==
          ai::MetadataValues::VALUE_FALSE);
    CHECK(info.attributes.at(ai::MetadataKeys::SUPPORTS_AUDIO) ==
          ai::MetadataValues::VALUE_FALSE);
    CHECK(info.attributes.at(ai::MetadataKeys::MULTIMODAL) ==
          ai::MetadataValues::VALUE_FALSE);
  }
}
