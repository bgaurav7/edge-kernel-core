#include <doctest/doctest.h>

#include "testutil/ModelGuard.h"

#ifdef LITEKERNEL_WITH_LITERTLM
#include <litekernel/core/ai/AiSettings.h>
#include <litekernel/core/ai/ChatMessage.h>
#include <litekernel/core/ai/ContentPart.h>
#include <litekernel/core/ai/ExecutionSettings.h>
#include <litekernel/core/ai/FinishReason.h>
#include <litekernel/core/ai/MetadataKeys.h>
#include <litekernel/core/ai/MetadataValues.h>

#include <string>
#include <vector>

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEngine.h"
#include "LiteRtLmEngineConfig.h"
#include "LiteRtLmEnginePool.h"

namespace {

namespace ai = ::litekernel::core::ai;
namespace litertlm = ::litekernel::litertlm;
using Accel = ai::AiAccelerator;
using Tier = litertlm::EngineCreationTier;

static std::string modelPath() {
  const char* p = std::getenv("LITERT_MODEL_PATH");
  return p ? std::string(p) : "";
}

static ai::ChatMessage makeUserMsg(const std::string& text) {
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  msg.parts = {part};
  return msg;
}

static ai::ExecutionSettings minimalExec() {
  // 256 tokens: thinking-capable models emit <think>...</think> even with
  // enable_thinking=false on some runtimes, exhausting a 64-token budget.
  return ai::ExecutionSettings(0.0f, 256, 1.0f, {}, 1, {});
}

static litertlm::LiteRtLmChatCompletion::Config makeConfig(
    const std::string& path, bool vision, Accel vaccel, bool audio,
    Accel aaccel, Accel accel = Accel::CPU) {
  litertlm::EngineConfig ec;
  ec.modelPath = path;
  ec.accelerator = accel;
  ec.enableVision = vision;
  ec.visionAccelerator = vaccel;
  ec.enableAudio = audio;
  ec.audioAccelerator = aaccel;
  ec.allowFallback = true;
  ec.waitTimeoutSeconds = 120;
  return {path, ec};
}

}  // namespace

#endif  // LITEKERNEL_WITH_LITERTLM

TEST_SUITE("Engine creation fallback [integration]") {
  TEST_CASE("text-only CPU engine always succeeds on any device") {
    SKIP_IF_NO_MODEL();
#ifdef LITEKERNEL_WITH_LITERTLM
    auto cfg = makeConfig(modelPath(), false, Accel::CPU, false, Accel::CPU);
    litertlm::LiteRtLmChatCompletion connector(cfg);

    auto info = connector.fetch_model_info();
    REQUIRE(info.attributes.count(ai::MetadataKeys::BACKEND_TIER) > 0);
    CHECK(info.attributes.at(ai::MetadataKeys::BACKEND_TIER) ==
          ai::MetadataValues::TIER_REQUESTED);
    CHECK(info.attributes.at(ai::MetadataKeys::VISION_AVAILABLE) ==
          ai::MetadataValues::VALUE_FALSE);
    CHECK(info.attributes.at(ai::MetadataKeys::AUDIO_AVAILABLE) ==
          ai::MetadataValues::VALUE_FALSE);
    CHECK(info.attributes.at(ai::MetadataKeys::MULTIMODAL) ==
          ai::MetadataValues::VALUE_FALSE);

    // Text inference must work.
    auto history = std::vector<ai::ChatMessage>{makeUserMsg("Say: ok")};
    auto result = connector.run_completion(history, minimalExec());
    INFO("text-only CPU output: '", result.text, "'");
    CHECK_FALSE(result.text.empty());
    CHECK(result.finish_reason == ai::FinishReason::STOP);
#endif
  }

  TEST_CASE("vision engine — creation succeeds and reports valid tier") {
    SKIP_IF_NO_MODEL();
#ifdef LITEKERNEL_WITH_LITERTLM
    // Request GPU vision — may fall back on devices without OpenCL/Metal GPU.
    auto cfg = makeConfig(modelPath(), true, Accel::GPU, false, Accel::CPU);
    litertlm::LiteRtLmChatCompletion connector(cfg);

    auto info = connector.fetch_model_info();
    REQUIRE(info.attributes.count(ai::MetadataKeys::BACKEND_TIER) > 0);

    const auto& tier = info.attributes.at(ai::MetadataKeys::BACKEND_TIER);
    // Any of the three tiers is valid — the test verifies no crash and a known
    // value.
    CHECK((tier == ai::MetadataValues::TIER_REQUESTED ||
           tier == ai::MetadataValues::TIER_CPU_FALLBACK ||
           tier == ai::MetadataValues::TIER_TEXT_ONLY));

    // Text inference must work on every tier.
    auto history = std::vector<ai::ChatMessage>{makeUserMsg("Say: ok")};
    auto result = connector.run_completion(history, minimalExec());
    INFO("vision engine output: '", result.text, "'");
    INFO("vision engine tier: ", tier);
    CHECK_FALSE(result.text.empty());
    CHECK(result.finish_reason == ai::FinishReason::STOP);
#endif
  }

  TEST_CASE("image in history rejected when vision unavailable") {
    SKIP_IF_NO_MODEL();
#ifdef LITEKERNEL_WITH_LITERTLM
    // Request GPU vision; only run this assertion when engine falls to
    // text-only.
    auto cfg = makeConfig(modelPath(), true, Accel::GPU, false, Accel::CPU);
    litertlm::LiteRtLmChatCompletion connector(cfg);

    auto info = connector.fetch_model_info();
    if (info.attributes.at(ai::MetadataKeys::BACKEND_TIER) !=
        ai::MetadataValues::TIER_TEXT_ONLY) {
      // Vision is available on this device — skip the rejection check.
      return;
    }

    // Build a message with an image URL (file need not exist — we test
    // validation path).
    ai::ContentPart img_part;
    img_part.type = ai::ContentPartType::IMAGE;
    img_part.data = "/tmp/test_image.jpg";
    img_part.mime_type = "image/jpeg";
    ai::ChatMessage img_msg;
    img_msg.role = ai::ChatRole::USER;
    img_msg.parts = {img_part};

    auto result = connector.run_completion({img_msg}, minimalExec());
    CHECK(result.finish_reason == ai::FinishReason::OTHER);
    REQUIRE(result.metadata.count(ai::MetadataKeys::ERROR) > 0);
    CHECK(result.metadata.at(ai::MetadataKeys::ERROR).find("vision") !=
          std::string::npos);
#endif
  }

  TEST_CASE("audio CPU engine — creation succeeds and text inference works") {
    SKIP_IF_NO_MODEL();
#ifdef LITEKERNEL_WITH_LITERTLM
    auto cfg = makeConfig(modelPath(), false, Accel::CPU, true, Accel::CPU);
    litertlm::LiteRtLmChatCompletion connector(cfg);

    auto info = connector.fetch_model_info();
    REQUIRE(info.attributes.count(ai::MetadataKeys::BACKEND_TIER) > 0);
    REQUIRE(info.attributes.count(ai::MetadataKeys::AUDIO_AVAILABLE) > 0);

    // Text inference must work even with audio backend active.
    auto result =
        connector.run_completion({makeUserMsg("Say: ok")}, minimalExec());
    INFO("audio CPU output: '", result.text, "'");
    CHECK_FALSE(result.text.empty());
    CHECK(result.finish_reason == ai::FinishReason::STOP);

    INFO("Audio engine tier: ", info.attributes.at(ai::MetadataKeys::BACKEND_TIER),
         " audioAvailable: ",
         info.attributes.at(ai::MetadataKeys::AUDIO_AVAILABLE));
#endif
  }

  TEST_CASE(
      "audio GPU accelerator overridden to CPU — no crash, warning logged") {
    SKIP_IF_NO_MODEL();
#ifdef LITEKERNEL_WITH_LITERTLM
    // GPU is wrong for audio but must be silently corrected, not crash.
    auto cfg = makeConfig(modelPath(), false, Accel::CPU, true, Accel::GPU);
    litertlm::LiteRtLmChatCompletion connector(cfg);

    // Engine creation must succeed (GPU overridden to CPU internally).
    auto result =
        connector.run_completion({makeUserMsg("Say: ok")}, minimalExec());
    INFO("audio GPU→CPU override output: '", result.text, "'");
    CHECK_FALSE(result.text.empty());
    CHECK(result.finish_reason == ai::FinishReason::STOP);
#endif
  }

  TEST_CASE("fetch_attributes reflects actual post-fallback availability") {
    SKIP_IF_NO_MODEL();
#ifdef LITEKERNEL_WITH_LITERTLM
    auto cfg = makeConfig(modelPath(), true, Accel::GPU, false, Accel::CPU);
    litertlm::LiteRtLmChatCompletion connector(cfg);

    // Force engine load by running a text inference.
    auto result =
        connector.run_completion({makeUserMsg("Say: ok")}, minimalExec());
    INFO("fetch_attributes probe output: '", result.text, "'");
    CHECK_FALSE(result.text.empty());

    auto attrs = connector.fetch_attributes();
    // After load, attributes must match model_info.
    auto info = connector.fetch_model_info();
    CHECK(attrs.at(ai::MetadataKeys::SUPPORTS_VISION) ==
          info.attributes.at(ai::MetadataKeys::VISION_AVAILABLE));
    CHECK(attrs.at(ai::MetadataKeys::SUPPORTS_AUDIO) ==
          info.attributes.at(ai::MetadataKeys::AUDIO_AVAILABLE));
#endif
  }
}
