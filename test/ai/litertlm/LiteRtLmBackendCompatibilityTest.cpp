#include <doctest/doctest.h>

#ifdef LITEKERNEL_WITH_LITERTLM

#include <litekernel/core/ai/AiSettings.h>
#include <litekernel/core/ai/ChatMessage.h>
#include <litekernel/core/ai/ContentPart.h>
#include <litekernel/core/ai/ExecutionSettings.h>
#include <litekernel/core/ai/MetadataKeys.h>

#include <string>

#include "LiteRtLmBackendResolver.h"
#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEngine.h"
#include "LiteRtLmEngineConfig.h"
#include "testutil/ModelGuard.h"

namespace {

namespace ai = ::litekernel::core::ai;
namespace litertlm = ::litekernel::litertlm;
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
  litertlm::LiteRtLmEngine engine(cfg);
  auto lease = engine.acquireLease();
  if (!lease.ok()) {
    MESSAGE("GPU engine unavailable: " << lease.status().message());
    return false;
  }
  return true;
}

static litertlm::LiteRtLmChatCompletion::Config makeConfig(
    const std::string& modelPath, Accel accel, bool vision = false,
    bool audio = false, Accel vAccel = Accel::GPU, bool mtp = false) {
  litertlm::EngineConfig eng;
  eng.modelPath = modelPath;
  eng.accelerator = accel;
  eng.allowFallback = false;
  eng.enableVision = vision;
  eng.enableAudio = audio;
  eng.visionAccelerator = vAccel;
  eng.audioAccelerator = Accel::CPU;
  eng.probeMultimodalOnInit = false;
  eng.enableSpeculativeDecoding = mtp;
  litertlm::LiteRtLmChatCompletion::Config cfg;
  cfg.modelId = modelPath;
  cfg.engineConfig = eng;
  return cfg;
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

    litertlm::LiteRtLmChatCompletion cc(makeConfig(model, Accel::CPU));
    const auto result =
        cc.run_completion({makeTextMsg("Say one word.")}, shortExecSettings());
    INFO("text CPU output: '", result.text, "'");
    CHECK(!result.text.empty());
  }

  TEST_CASE("text GPU: engine init and inference") {
    SKIP_IF_NO_MODEL();
    const std::string model = getLiteRtModelPath();

    if (!gpuEngineAvailable(model)) return;

    litertlm::LiteRtLmChatCompletion cc(makeConfig(model, Accel::GPU));
    const auto result =
        cc.run_completion({makeTextMsg("Say one word.")}, shortExecSettings());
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

    litertlm::LiteRtLmChatCompletion cc(
        makeConfig(model, Accel::CPU, false, false, Accel::GPU, /*mtp=*/true));
    const auto result =
        cc.run_completion({makeTextMsg("Say one word.")}, shortExecSettings());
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

    litertlm::LiteRtLmChatCompletion cc(
        makeConfig(model, Accel::GPU, false, false, Accel::GPU, /*mtp=*/true));
    const auto result =
        cc.run_completion({makeTextMsg("Say one word.")}, shortExecSettings());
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

    litertlm::LiteRtLmChatCompletion cc(
        makeConfig(model, Accel::GPU, /*vision=*/true, false, Accel::GPU));
    const auto result = cc.run_completion(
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

    litertlm::LiteRtLmChatCompletion cc(
        makeConfig(model, Accel::CPU, /*vision=*/true, false, Accel::GPU));
    const auto result = cc.run_completion(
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

    litertlm::LiteRtLmChatCompletion cc(
        makeConfig(model, Accel::CPU, /*vision=*/true, false, Accel::CPU));
    const auto result = cc.run_completion(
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

    litertlm::LiteRtLmChatCompletion cc(
        makeConfig(model, Accel::CPU, false, /*audio=*/true));
    const auto result = cc.run_completion(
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

#endif  // LITEKERNEL_WITH_LITERTLM
