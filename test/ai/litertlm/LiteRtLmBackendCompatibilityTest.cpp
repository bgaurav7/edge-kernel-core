#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

#include "testutil/ModelGuard.h"

#include "LiteRtLmBackendResolver.h"
#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEngine.h"
#include "LiteRtLmEngineConfig.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>

#include <string>

namespace {

namespace ck = cortexkernel::litertlm;
namespace ck_core = com::cortexswarm::cortexkernel::core;
using Accel = com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator;

static ck_core::ChatMessage makeTextMsg(const std::string& text) {
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::USER;
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

static ck_core::ChatMessage makeImageMsg(const std::string& text,
                                          const std::string& imagePath) {
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::USER;
  ck_core::ContentPart textPart;
  textPart.type = ck_core::ContentPartType::TEXT;
  textPart.text = text;
  ck_core::ContentPart imgPart;
  imgPart.type = ck_core::ContentPartType::IMAGE;
  imgPart.image_url = imagePath;
  msg.parts = {textPart, imgPart};
  return msg;
}

static ck_core::ChatMessage makeAudioMsg(const std::string& text,
                                          const std::string& audioPath) {
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::USER;
  ck_core::ContentPart textPart;
  textPart.type = ck_core::ContentPartType::TEXT;
  textPart.text = text;
  ck_core::ContentPart audioPart;
  audioPart.type = ck_core::ContentPartType::AUDIO;
  audioPart.image_url = audioPath;
  msg.parts = {textPart, audioPart};
  return msg;
}

// Returns true if GPU engine can be initialised; logs reason and returns false otherwise.
static bool gpuEngineAvailable(const std::string& modelPath) {
  ck::EngineConfig cfg;
  cfg.modelPath = modelPath;
  cfg.accelerator = Accel::GPU;
  cfg.allowFallback = false;
  ck::LiteRtLmEngine engine(cfg);
  auto lease = engine.acquireLease();
  if (!lease.ok()) {
    MESSAGE("GPU engine unavailable: " << lease.status().message());
    return false;
  }
  return true;
}

static ck::LiteRtLmChatCompletion::Config makeConfig(
    const std::string& modelPath,
    Accel accel,
    bool vision = false,
    bool audio  = false,
    Accel vAccel = Accel::GPU,
    bool mtp    = false) {
  ck::EngineConfig eng;
  eng.modelPath           = modelPath;
  eng.accelerator         = accel;
  eng.allowFallback       = false;
  eng.enableVision        = vision;
  eng.enableAudio         = audio;
  eng.visionAccelerator   = vAccel;
  eng.audioAccelerator    = Accel::CPU;
  eng.probeMultimodalOnInit = false;
  eng.enableSpeculativeDecoding = mtp;
  ck::LiteRtLmChatCompletion::Config cfg;
  cfg.modelId     = modelPath;
  cfg.engineConfig = eng;
  return cfg;
}

static ck_core::ExecutionSettings shortExecSettings() {
  ck_core::ExecutionSettings s;
  return s;
}

}  // namespace

TEST_SUITE("LiteRtLmBackendCompatibility") {

  TEST_CASE("text CPU: engine init and inference") {
    SKIP_IF_NO_MODEL();
    const std::string model = getLiteRtModelPath();

    ck::LiteRtLmChatCompletion cc(makeConfig(model, Accel::CPU));
    const auto result = cc.run_completion({makeTextMsg("Say one word.")},
                                          shortExecSettings());
    INFO("text CPU output: '", result.text, "'");
    CHECK(!result.text.empty());
  }

  TEST_CASE("text GPU: engine init and inference") {
    SKIP_IF_NO_MODEL();
    const std::string model = getLiteRtModelPath();

    if (!gpuEngineAvailable(model)) return;

    ck::LiteRtLmChatCompletion cc(makeConfig(model, Accel::GPU));
    const auto result = cc.run_completion({makeTextMsg("Say one word.")},
                                          shortExecSettings());
    INFO("text GPU output: '", result.text, "'");
    CHECK(!result.text.empty());
  }

  TEST_CASE("text CPU + MTP speculative decoding") {
    SKIP_IF_NO_MODEL();
    const std::string model = getLiteRtModelPath();

    const auto caps = ck::detectModelCapabilities(model);
    if (!caps.hasMtpDrafter) {
      MESSAGE("Model has no kTfLiteMtpDrafter — skipping MTP test");
      return;
    }

    ck::LiteRtLmChatCompletion cc(
        makeConfig(model, Accel::CPU, false, false, Accel::GPU, /*mtp=*/true));
    const auto result = cc.run_completion({makeTextMsg("Say one word.")},
                                          shortExecSettings());
    INFO("text CPU+MTP output: '", result.text, "'");
    CHECK(!result.text.empty());
  }

  TEST_CASE("text GPU + MTP speculative decoding") {
    SKIP_IF_NO_MODEL();
    const std::string model = getLiteRtModelPath();

    const auto caps = ck::detectModelCapabilities(model);
    if (!caps.hasMtpDrafter) {
      MESSAGE("Model has no kTfLiteMtpDrafter — skipping MTP test");
      return;
    }
    if (!gpuEngineAvailable(model)) return;

    ck::LiteRtLmChatCompletion cc(
        makeConfig(model, Accel::GPU, false, false, Accel::GPU, /*mtp=*/true));
    const auto result = cc.run_completion({makeTextMsg("Say one word.")},
                                          shortExecSettings());
    INFO("text GPU+MTP output: '", result.text, "'");
    CHECK(!result.text.empty());
  }

  TEST_CASE("vision GPU text + GPU vision: engine init and inference") {
    SKIP_IF_NO_MODEL();
    SKIP_IF_NO_IMAGE();
    const std::string model = getLiteRtModelPath();
    const std::string imagePath = getLiteRtImagePath();

    const auto caps = ck::detectModelCapabilities(model);
    if (!caps.hasVision) {
      MESSAGE("Model has no vision section — skipping vision test");
      return;
    }
    if (!gpuEngineAvailable(model)) return;

    ck::LiteRtLmChatCompletion cc(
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

    const auto caps = ck::detectModelCapabilities(model);
    if (!caps.hasVision) {
      MESSAGE("Model has no vision section — skipping vision test");
      return;
    }
    if (!gpuEngineAvailable(model)) {
      MESSAGE("GPU dylib absent — falling through to CPU vision");
    }

    ck::LiteRtLmChatCompletion cc(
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

    const auto caps = ck::detectModelCapabilities(model);
    if (!caps.hasVision) {
      MESSAGE("Model has no vision section — skipping vision test");
      return;
    }

    ck::LiteRtLmChatCompletion cc(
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

    const auto caps = ck::detectModelCapabilities(model);
    if (!caps.hasAudio) {
      MESSAGE("Model has no audio section — skipping audio test");
      return;
    }

    ck::LiteRtLmChatCompletion cc(
        makeConfig(model, Accel::CPU, false, /*audio=*/true));
    const auto result = cc.run_completion(
        {makeAudioMsg("Transcribe briefly.", audioPath)}, shortExecSettings());
    INFO("audio CPU output: '", result.text, "'");
    CHECK(!result.text.empty());
  }

  TEST_CASE("model capabilities detection is deterministic") {
    SKIP_IF_NO_MODEL();
    const std::string model = getLiteRtModelPath();

    const auto caps1 = ck::detectModelCapabilities(model);
    const auto caps2 = ck::detectModelCapabilities(model);

    CHECK(caps1.hasVision  == caps2.hasVision);
    CHECK(caps1.hasAudio   == caps2.hasAudio);
    CHECK(caps1.hasMtpDrafter == caps2.hasMtpDrafter);
    CHECK(caps1.hasNpuSections == caps2.hasNpuSections);
    CHECK(caps1.contextWindowTokens == caps2.contextWindowTokens);
  }
}

#endif  // CK_WITH_LITERTLM
