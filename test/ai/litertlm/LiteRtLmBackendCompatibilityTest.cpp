#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/ChatCompletionConnector.h>
#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ContentPart.h>
#include <cortexkernel/core/ai/ExecutionSettings.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLm.h>

#include <string>

#include "LiteRtLmBackendResolver.h"
#include "LiteRtLmEngineConfig.h"
#include "testutil/LiteRtLmTestEngine.h"
#include "testutil/ModelGuard.h"

namespace {

namespace ai = ::cortexkernel::core::ai;
namespace litertlm = ::cortexkernel::litertlm;
using Accel = ai::AiAccelerator;

static ai::ChatMessage makeTextMsg(const std::string& text) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

static ai::ChatMessage makeImageMsg(const std::string& text,
                                    const std::string& imagePath) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  ai::ContentPart textPart;
  textPart.type = ai::ContentPartType::TEXT;
  textPart.text = text;
  ai::ContentPart imgPart;
  imgPart.type = ai::ContentPartType::IMAGE;
  imgPart.data = imagePath;
  imgPart.mime_type = "image/jpeg";
  msg.parts = {textPart, imgPart};
  return msg;
}

static ai::ChatMessage makeAudioMsg(const std::string& text,
                                    const std::string& audioPath) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  ai::ContentPart textPart;
  textPart.type = ai::ContentPartType::TEXT;
  textPart.text = text;
  ai::ContentPart audioPart;
  audioPart.type = ai::ContentPartType::AUDIO;
  audioPart.data = audioPath;
  audioPart.mime_type = "audio/wav";
  msg.parts = {textPart, audioPart};
  return msg;
}

// Returns true if GPU engine can be initialised; logs reason and returns false
// otherwise.
static bool gpuEngineAvailable(const std::string& modelPath) {
  litertlm::EngineConfig cfg;
  cfg.modelPath = modelPath;
  cfg.accelerator = Accel::GPU;
  cfg.allowFallback = false;
  if (!litertlm::testutil::loadTestEngine(cfg)) {
    MESSAGE("GPU engine unavailable");
    return false;
  }
  return true;
}

static ai::AiSettings makeSettings(const std::string& modelPath, Accel accel,
                                   bool vision = false, bool audio = false,
                                   Accel vAccel = Accel::GPU, bool mtp = false) {
  ai::AiSettings s;
  s.model_path = modelPath;
  s.accelerator = accel;
  s.allow_fallback = false;
  s.enable_vision = vision;
  s.enable_audio = audio;
  s.vision_accelerator = vAccel;
  s.audio_accelerator = Accel::CPU;
  s.probe_multimodal_on_init = false;
  s.enable_speculative_decoding = mtp;
  return s;
}

static std::shared_ptr<ai::ChatCompletionConnector> makeChat(
    const std::string& modelPath, Accel accel, bool vision = false,
    bool audio = false, Accel vAccel = Accel::GPU, bool mtp = false) {
  return ai::litertlm::LiteRtLm::make_chat_completion(
      modelPath, makeSettings(modelPath, accel, vision, audio, vAccel, mtp));
}

static ai::ExecutionSettings shortExecSettings() {
  ai::ExecutionSettings s;
  return s;
}

}  // namespace

TEST_SUITE("LiteRtLmBackendCompatibility") {
  TEST_CASE("text CPU: engine init and inference") {
    SKIP_IF_NO_MODEL();
    const std::string model = getLiteRtModelPath();

    auto cc = makeChat(model, Accel::CPU);
    REQUIRE(cc != nullptr);
    const auto result =
        cc->run_completion({makeTextMsg("Say one word.")}, shortExecSettings());
    INFO("text CPU output: '", result.text, "'");
    CHECK(!result.text.empty());
  }

  TEST_CASE("text GPU: engine init and inference") {
    SKIP_IF_NO_MODEL();
    const std::string model = getLiteRtModelPath();

    if (!gpuEngineAvailable(model)) return;

    auto cc = makeChat(model, Accel::GPU);
    REQUIRE(cc != nullptr);
    const auto result =
        cc->run_completion({makeTextMsg("Say one word.")}, shortExecSettings());
    INFO("text GPU output: '", result.text, "'");
    CHECK(!result.text.empty());
  }

  TEST_CASE("text CPU + MTP speculative decoding") {
    SKIP_IF_NO_MODEL();
    const std::string model = getLiteRtModelPath();

    const auto caps = litertlm::detectModelCapabilities(model);
    if (!caps.hasMtpDrafter) {
      MESSAGE("Model has no kTfLiteMtpDrafter — skipping MTP test");
      return;
    }

    auto cc = makeChat(model, Accel::CPU, false, false, Accel::GPU, /*mtp=*/true);
    REQUIRE(cc != nullptr);
    const auto result =
        cc->run_completion({makeTextMsg("Say one word.")}, shortExecSettings());
    INFO("text CPU+MTP output: '", result.text, "'");
    CHECK(!result.text.empty());
  }

  TEST_CASE("text GPU + MTP speculative decoding") {
    SKIP_IF_NO_MODEL();
    const std::string model = getLiteRtModelPath();

    const auto caps = litertlm::detectModelCapabilities(model);
    if (!caps.hasMtpDrafter) {
      MESSAGE("Model has no kTfLiteMtpDrafter — skipping MTP test");
      return;
    }
    if (!gpuEngineAvailable(model)) return;

    auto cc = makeChat(model, Accel::GPU, false, false, Accel::GPU, /*mtp=*/true);
    REQUIRE(cc != nullptr);
    const auto result =
        cc->run_completion({makeTextMsg("Say one word.")}, shortExecSettings());
    INFO("text GPU+MTP output: '", result.text, "'");
    CHECK(!result.text.empty());
  }

  TEST_CASE("vision GPU text + GPU vision: engine init and inference") {
    SKIP_IF_NO_MODEL();
    SKIP_IF_NO_IMAGE();
    const std::string model = getLiteRtModelPath();
    const std::string imagePath = getLiteRtImagePath();

    const auto caps = litertlm::detectModelCapabilities(model);
    if (!caps.hasVision) {
      MESSAGE("Model has no vision section — skipping vision test");
      return;
    }
    if (!gpuEngineAvailable(model)) return;

    auto cc = makeChat(model, Accel::GPU, /*vision=*/true, false, Accel::GPU);
    REQUIRE(cc != nullptr);
    const auto result = cc->run_completion(
        {makeImageMsg("Describe briefly.", imagePath)}, shortExecSettings());
    INFO("vision GPU+GPU output: '", result.text, "'");
    CHECK(!result.text.empty());
  }

  TEST_CASE("vision CPU text + GPU vision: engine init and inference") {
    SKIP_IF_NO_MODEL();
    SKIP_IF_NO_IMAGE();
    const std::string model = getLiteRtModelPath();
    const std::string imagePath = getLiteRtImagePath();

    const auto caps = litertlm::detectModelCapabilities(model);
    if (!caps.hasVision) {
      MESSAGE("Model has no vision section — skipping vision test");
      return;
    }
    if (!gpuEngineAvailable(model)) {
      MESSAGE("GPU dylib absent — falling through to CPU vision");
    }

    auto cc = makeChat(model, Accel::CPU, /*vision=*/true, false, Accel::GPU);
    REQUIRE(cc != nullptr);
    const auto result = cc->run_completion(
        {makeImageMsg("Describe briefly.", imagePath)}, shortExecSettings());
    INFO("vision CPU+GPU output: '", result.text, "'");
    CHECK(!result.text.empty());
  }

  TEST_CASE("vision CPU text + CPU vision: engine init and inference") {
    SKIP_IF_NO_MODEL();
    SKIP_IF_NO_IMAGE();
    const std::string model = getLiteRtModelPath();
    const std::string imagePath = getLiteRtImagePath();

    const auto caps = litertlm::detectModelCapabilities(model);
    if (!caps.hasVision) {
      MESSAGE("Model has no vision section — skipping vision test");
      return;
    }

    auto cc = makeChat(model, Accel::CPU, /*vision=*/true, false, Accel::CPU);
    REQUIRE(cc != nullptr);
    const auto result = cc->run_completion(
        {makeImageMsg("Describe briefly.", imagePath)}, shortExecSettings());
    INFO("vision CPU+CPU output: '", result.text, "'");
    CHECK(!result.text.empty());
  }

  TEST_CASE("audio CPU text + CPU audio: engine init and inference") {
    SKIP_IF_NO_MODEL();
    SKIP_IF_NO_AUDIO();
    const std::string model = getLiteRtModelPath();
    const std::string audioPath = getLiteRtAudioPath();

    const auto caps = litertlm::detectModelCapabilities(model);
    if (!caps.hasAudio) {
      MESSAGE("Model has no audio section — skipping audio test");
      return;
    }

    auto cc = makeChat(model, Accel::CPU, false, /*audio=*/true);
    REQUIRE(cc != nullptr);
    const auto result = cc->run_completion(
        {makeAudioMsg("Transcribe briefly.", audioPath)}, shortExecSettings());
    INFO("audio CPU output: '", result.text, "'");
    CHECK(!result.text.empty());
  }

  TEST_CASE("model capabilities detection is deterministic") {
    SKIP_IF_NO_MODEL();
    const std::string model = getLiteRtModelPath();

    const auto caps1 = litertlm::detectModelCapabilities(model);
    const auto caps2 = litertlm::detectModelCapabilities(model);

    CHECK(caps1.hasVision == caps2.hasVision);
    CHECK(caps1.hasAudio == caps2.hasAudio);
    CHECK(caps1.hasMtpDrafter == caps2.hasMtpDrafter);
    CHECK(caps1.hasNpuSections == caps2.hasNpuSections);
    CHECK(caps1.contextWindowTokens == caps2.contextWindowTokens);
  }
}

#endif  // CK_WITH_LITERTLM
