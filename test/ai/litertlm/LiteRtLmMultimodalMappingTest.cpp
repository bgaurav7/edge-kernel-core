#include <doctest/doctest.h>

#include "LiteRtLmChatMapping.h"
#include "LiteRtLmEnginePool.h"
#include "LiteRtLmMultimodalMapping.h"

#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>

#include <nlohmann/json.hpp>

namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_lm = cortexkernel::litertlm;

namespace {

ck_core::ContentPart makeTextPart(const std::string& text) {
  ck_core::ContentPart p;
  p.type = ck_core::ContentPartType::TEXT;
  p.text = text;
  return p;
}

ck_core::ContentPart makeImagePathPart(const std::string& path) {
  ck_core::ContentPart p;
  p.type = ck_core::ContentPartType::IMAGE;
  p.image_url = path;
  return p;
}

ck_core::ContentPart makeImageBlobPart(std::vector<int8_t> bytes) {
  ck_core::ContentPart p;
  p.type = ck_core::ContentPartType::IMAGE;
  p.image_bytes = std::move(bytes);
  return p;
}

ck_core::ContentPart makeAudioPathPart(const std::string& path) {
  ck_core::ContentPart p;
  p.type = ck_core::ContentPartType::AUDIO;
  p.audio_url = path;
  return p;
}

ck_core::ContentPart makeAudioBlobPart(std::vector<int8_t> bytes) {
  ck_core::ContentPart p;
  p.type = ck_core::ContentPartType::AUDIO;
  p.audio_bytes = std::move(bytes);
  return p;
}

ck_core::ContentPart makeInvalidImagePart() {
  ck_core::ContentPart p;
  p.type = ck_core::ContentPartType::IMAGE;
  // Neither image_url nor image_bytes set.
  return p;
}

ck_core::ChatMessage makeMsg(
    ck_core::ChatRole role,
    std::vector<ck_core::ContentPart> parts) {
  ck_core::ChatMessage msg;
  msg.role = role;
  msg.parts = std::move(parts);
  return msg;
}

}  // namespace

// ─── LiteRtLmMultimodalMapping ───────────────────────────────────────────────

TEST_SUITE("LiteRtLmMultimodalMapping — offline unit tests") {

  TEST_CASE("IMAGE path → type:image path JSON") {
    auto part = makeImagePathPart("/path/to/image.jpg");
    auto json = ck_lm::LiteRtLmMultimodalMapping::toImagePart(part);
    REQUIRE(json.has_value());
    CHECK(json->at("type") == "image");
    CHECK(json->contains("path"));
    CHECK(!json->contains("blob"));
  }

  TEST_CASE("IMAGE blob → type:image blob JSON with base64") {
    auto part = makeImageBlobPart({static_cast<int8_t>(0xFF), static_cast<int8_t>(0xD8),
                                   static_cast<int8_t>(0xFF)});
    auto json = ck_lm::LiteRtLmMultimodalMapping::toImagePart(part);
    REQUIRE(json.has_value());
    CHECK(json->at("type") == "image");
    CHECK(json->contains("blob"));
    CHECK(!json->at("blob").get<std::string>().empty());
    CHECK(!json->contains("path"));
  }

  TEST_CASE("IMAGE path takes priority over blob") {
    ck_core::ContentPart part;
    part.type = ck_core::ContentPartType::IMAGE;
    part.image_url = "/path/to/image.jpg";
    part.image_bytes = std::vector<int8_t>{static_cast<int8_t>(0xFF), static_cast<int8_t>(0xD8)};

    auto json = ck_lm::LiteRtLmMultimodalMapping::toImagePart(part);
    REQUIRE(json.has_value());
    CHECK(json->contains("path"));
    CHECK(!json->contains("blob"));
  }

  TEST_CASE("IMAGE with no path or data returns nullopt") {
    auto part = makeInvalidImagePart();
    auto json = ck_lm::LiteRtLmMultimodalMapping::toImagePart(part);
    CHECK(!json.has_value());
  }

  TEST_CASE("toImagePart returns nullopt for non-IMAGE part") {
    auto part = makeTextPart("hello");
    auto json = ck_lm::LiteRtLmMultimodalMapping::toImagePart(part);
    CHECK(!json.has_value());
  }

  TEST_CASE("AUDIO path → type:audio path JSON") {
    auto part = makeAudioPathPart("/path/to/audio.wav");
    auto json = ck_lm::LiteRtLmMultimodalMapping::toAudioPart(part);
    REQUIRE(json.has_value());
    CHECK(json->at("type") == "audio");
    CHECK(json->at("path") == "/path/to/audio.wav");
    CHECK(!json->contains("blob"));
  }

  TEST_CASE("AUDIO blob → type:audio blob JSON") {
    auto part = makeAudioBlobPart(
        {static_cast<int8_t>(0x52), static_cast<int8_t>(0x49),
         static_cast<int8_t>(0x46), static_cast<int8_t>(0x46)});
    auto json = ck_lm::LiteRtLmMultimodalMapping::toAudioPart(part);
    REQUIRE(json.has_value());
    CHECK(json->at("type") == "audio");
    CHECK(json->contains("blob"));
    CHECK(!json->contains("path"));
  }

  TEST_CASE("AUDIO path takes priority over blob") {
    ck_core::ContentPart part;
    part.type = ck_core::ContentPartType::AUDIO;
    part.audio_url = "/path/to/audio.wav";
    part.audio_bytes = std::vector<int8_t>{static_cast<int8_t>(0x52)};

    auto json = ck_lm::LiteRtLmMultimodalMapping::toAudioPart(part);
    REQUIRE(json.has_value());
    CHECK(json->contains("path"));
    CHECK(!json->contains("blob"));
  }

  TEST_CASE("AUDIO with no path or data returns nullopt") {
    ck_core::ContentPart part;
    part.type = ck_core::ContentPartType::AUDIO;
    auto json = ck_lm::LiteRtLmMultimodalMapping::toAudioPart(part);
    CHECK(!json.has_value());
  }

  TEST_CASE("toAudioPart returns nullopt for non-AUDIO part") {
    auto part = makeTextPart("hello");
    auto json = ck_lm::LiteRtLmMultimodalMapping::toAudioPart(part);
    CHECK(!json.has_value());
  }

  TEST_CASE("isMultimodal — true for IMAGE") {
    CHECK(ck_lm::LiteRtLmMultimodalMapping::isMultimodal(makeImagePathPart("/img.jpg")));
  }

  TEST_CASE("isMultimodal — true for AUDIO") {
    CHECK(ck_lm::LiteRtLmMultimodalMapping::isMultimodal(makeAudioPathPart("/audio.wav")));
  }

  TEST_CASE("isMultimodal — false for TEXT") {
    CHECK(!ck_lm::LiteRtLmMultimodalMapping::isMultimodal(makeTextPart("hello")));
  }

  TEST_CASE("containsImage — true when IMAGE present") {
    auto parts = std::vector<ck_core::ContentPart>{
        makeTextPart("hello"), makeImagePathPart("/img.jpg")};
    CHECK(ck_lm::LiteRtLmMultimodalMapping::containsImage(parts));
  }

  TEST_CASE("containsImage — false for text-only") {
    auto parts = std::vector<ck_core::ContentPart>{
        makeTextPart("hello"), makeTextPart("world")};
    CHECK(!ck_lm::LiteRtLmMultimodalMapping::containsImage(parts));
  }

  TEST_CASE("containsAudio — true when AUDIO present") {
    auto parts = std::vector<ck_core::ContentPart>{makeAudioPathPart("/audio.wav")};
    CHECK(ck_lm::LiteRtLmMultimodalMapping::containsAudio(parts));
  }

  TEST_CASE("containsAudio — false for text-only") {
    auto parts = std::vector<ck_core::ContentPart>{makeTextPart("hello")};
    CHECK(!ck_lm::LiteRtLmMultimodalMapping::containsAudio(parts));
  }

  TEST_CASE("isTextOnly — true for all TEXT") {
    auto parts = std::vector<ck_core::ContentPart>{
        makeTextPart("a"), makeTextPart("b")};
    CHECK(ck_lm::LiteRtLmMultimodalMapping::isTextOnly(parts));
  }

  TEST_CASE("isTextOnly — false when IMAGE present") {
    auto parts = std::vector<ck_core::ContentPart>{
        makeTextPart("describe: "), makeImagePathPart("/img.jpg")};
    CHECK(!ck_lm::LiteRtLmMultimodalMapping::isTextOnly(parts));
  }

  TEST_CASE("isTextOnly — false when AUDIO present") {
    auto parts = std::vector<ck_core::ContentPart>{makeAudioPathPart("/audio.wav")};
    CHECK(!ck_lm::LiteRtLmMultimodalMapping::isTextOnly(parts));
  }
}

// ─── LiteRtLmChatMapping multimodal extension ────────────────────────────────

TEST_SUITE("LiteRtLmChatMapping multimodal — offline unit tests") {

  TEST_CASE("TEXT-only single part — string content (E2 path unchanged)") {
    auto msg = makeMsg(ck_core::ChatRole::USER, {makeTextPart("hello")});
    auto json = ck_lm::ToLiteRtLmMessage(msg);
    CHECK(json["content"].is_string());
    CHECK(json["content"] == "hello");
  }

  TEST_CASE("IMAGE path part → array content") {
    auto msg = makeMsg(ck_core::ChatRole::USER,
                       {makeTextPart("Describe: "), makeImagePathPart("/images/cat.jpg")});
    auto json = ck_lm::ToLiteRtLmMessage(msg);
    REQUIRE(json["content"].is_array());
    REQUIRE(json["content"].size() == 2);
    CHECK(json["content"][0]["type"] == "text");
    CHECK(json["content"][1]["type"] == "image");
    CHECK(json["content"][1]["path"] == "/images/cat.jpg");
    CHECK(!json["content"][1].contains("blob"));
  }

  TEST_CASE("AUDIO path part → array content") {
    auto msg = makeMsg(ck_core::ChatRole::USER,
                       {makeTextPart("Transcribe: "),
                        makeAudioPathPart("/audio/recording.wav")});
    auto json = ck_lm::ToLiteRtLmMessage(msg);
    REQUIRE(json["content"].is_array());
    REQUIRE(json["content"].size() == 2);
    CHECK(json["content"][1]["type"] == "audio");
    CHECK(json["content"][1]["path"] == "/audio/recording.wav");
  }

  TEST_CASE("IMAGE blob part → array with blob field") {
    auto msg = makeMsg(
        ck_core::ChatRole::USER,
        {makeTextPart("What is this?"),
         makeImageBlobPart({static_cast<int8_t>(0xFF), static_cast<int8_t>(0xD8),
                            static_cast<int8_t>(0xFF), static_cast<int8_t>(0xE0)})});
    auto json = ck_lm::ToLiteRtLmMessage(msg);
    REQUIRE(json["content"].is_array());
    CHECK(json["content"][1]["type"] == "image");
    CHECK(json["content"][1].contains("blob"));
    CHECK(!json["content"][1].contains("path"));
  }

  TEST_CASE("AUDIO blob part → array with blob field") {
    auto msg = makeMsg(
        ck_core::ChatRole::USER,
        {makeAudioBlobPart({static_cast<int8_t>(0x52), static_cast<int8_t>(0x49)})});
    auto json = ck_lm::ToLiteRtLmMessage(msg);
    REQUIRE(json["content"].is_array());
    CHECK(json["content"][0]["type"] == "audio");
    CHECK(json["content"][0].contains("blob"));
  }

  TEST_CASE("multiple images in one message — all present in array") {
    auto msg = makeMsg(ck_core::ChatRole::USER,
                       {makeTextPart("Compare: "), makeImagePathPart("/img1.jpg"),
                        makeTextPart(" and "), makeImagePathPart("/img2.jpg")});
    auto json = ck_lm::ToLiteRtLmMessage(msg);
    REQUIRE(json["content"].is_array());
    CHECK(json["content"].size() == 4);
    CHECK(json["content"][1]["path"] == "/img1.jpg");
    CHECK(json["content"][3]["path"] == "/img2.jpg");
  }

  TEST_CASE("image + audio in one message — both in array") {
    auto msg = makeMsg(ck_core::ChatRole::USER,
                       {makeTextPart("Describe and transcribe: "),
                        makeImagePathPart("/img.jpg"),
                        makeAudioPathPart("/audio.wav")});
    auto json = ck_lm::ToLiteRtLmMessage(msg);
    REQUIRE(json["content"].is_array());
    CHECK(json["content"].size() == 3);
    CHECK(json["content"][1]["type"] == "image");
    CHECK(json["content"][2]["type"] == "audio");
  }

  TEST_CASE("invalid IMAGE part skipped — no crash, no entry in array") {
    auto msg = makeMsg(ck_core::ChatRole::USER,
                       {makeTextPart("text"), makeInvalidImagePart()});
    // Should not throw — invalid part skipped with warning.
    auto json = ck_lm::ToLiteRtLmMessage(msg);
    REQUIRE(json["content"].is_array());
    // Only the text part survives.
    CHECK(json["content"].size() == 1);
    CHECK(json["content"][0]["type"] == "text");
  }

  TEST_CASE("IMAGE-only message — no text part") {
    auto msg = makeMsg(ck_core::ChatRole::USER, {makeImagePathPart("/img.jpg")});
    auto json = ck_lm::ToLiteRtLmMessage(msg);
    REQUIRE(json["content"].is_array());
    CHECK(json["content"].size() == 1);
    CHECK(json["content"][0]["type"] == "image");
  }

  // ── Test 7.5 ────────────────────────────────────────────────────────────────
  // Deeper than existing "invalid IMAGE part skipped" test: adds INPUT
  // classification assertions (isMultimodal + containsImage) that are missing
  // from the existing test which only checks the output shape.

  TEST_CASE("7.5 invalid image part skipped — isMultimodal on input is true, output count 1") {
    auto invalid_img = makeInvalidImagePart();
    auto text_part = makeTextPart("Describe this image");
    std::vector<ck_core::ContentPart> parts = {text_part, invalid_img};

    // Input classification: an IMAGE part (even invalid) is multimodal
    CHECK(ck_lm::LiteRtLmMultimodalMapping::isMultimodal(invalid_img));
    // Input classification: the parts list contains an IMAGE
    CHECK(ck_lm::LiteRtLmMultimodalMapping::containsImage(parts));

    // Output: invalid image skipped, only text survives — count == 1
    auto msg = makeMsg(ck_core::ChatRole::USER, parts);
    auto json = ck_lm::ToLiteRtLmMessage(msg);
    REQUIRE(json["content"].is_array());
    CHECK(json["content"].size() == 1);
    CHECK(json["content"][0]["type"] == "text");
  }
}

// ─── LiteRtLmEngineKey multimodal fields ─────────────────────────────────────

TEST_SUITE("LiteRtLmEngineKey — multimodal key fields") {

  using namespace cortexkernel::litertlm;
  namespace lm_idl = com::cortexswarm::cortexkernel::ai::litertlm;

  TEST_CASE("keys with different visionAccelerator are not equal") {
    LiteRtLmEngineKey a;
    a.modelPath = "model.litertlm";
    a.enableVision = true;
    a.visionAccelerator = lm_idl::LiteRtLmAccelerator::GPU;

    LiteRtLmEngineKey b = a;
    b.visionAccelerator = lm_idl::LiteRtLmAccelerator::CPU;

    CHECK(!(a == b));
  }

  TEST_CASE("keys with different audioAccelerator are not equal") {
    LiteRtLmEngineKey a;
    a.modelPath = "model.litertlm";
    a.enableAudio = true;
    a.audioAccelerator = lm_idl::LiteRtLmAccelerator::CPU;

    LiteRtLmEngineKey b = a;
    b.audioAccelerator = lm_idl::LiteRtLmAccelerator::GPU;

    CHECK(!(a == b));
  }

  TEST_CASE("fromConfig includes vision and audio accelerators") {
    EngineConfig cfg;
    cfg.modelPath = "model.litertlm";
    cfg.enableVision = true;
    cfg.enableAudio = true;
    cfg.visionAccelerator = lm_idl::LiteRtLmAccelerator::GPU;
    cfg.audioAccelerator = lm_idl::LiteRtLmAccelerator::CPU;

    auto key = LiteRtLmEngineKey::fromConfig(cfg);
    CHECK(key.enableVision);
    CHECK(key.enableAudio);
    CHECK(key.visionAccelerator == lm_idl::LiteRtLmAccelerator::GPU);
    CHECK(key.audioAccelerator == lm_idl::LiteRtLmAccelerator::CPU);
  }

  // ── Test 7.6 ────────────────────────────────────────────────────────────────
  // Deeper than existing accelerator-field tests: verifies the boolean
  // enableVision/enableAudio flags participate in key equality, and that two
  // identical configs produce equal keys.

  TEST_CASE("7.6 engine key equality reflects vision and audio flags") {
    // Scenario A: enableVision differs → keys not equal
    EngineConfig cfg_a;
    cfg_a.modelPath = "model.litertlm";
    cfg_a.enableVision = true;
    cfg_a.enableAudio = false;

    EngineConfig cfg_b;
    cfg_b.modelPath = "model.litertlm";
    cfg_b.enableVision = false;
    cfg_b.enableAudio = false;

    CHECK(!(LiteRtLmEngineKey::fromConfig(cfg_a) == LiteRtLmEngineKey::fromConfig(cfg_b)));

    // Scenario B: identical configs → keys equal
    EngineConfig cfg_c = cfg_a;
    EngineConfig cfg_d = cfg_a;
    CHECK(LiteRtLmEngineKey::fromConfig(cfg_c) == LiteRtLmEngineKey::fromConfig(cfg_d));

    // Scenario C: enableAudio differs → keys not equal
    EngineConfig cfg_e;
    cfg_e.modelPath = "model.litertlm";
    cfg_e.enableVision = false;
    cfg_e.enableAudio = true;

    EngineConfig cfg_f;
    cfg_f.modelPath = "model.litertlm";
    cfg_f.enableVision = false;
    cfg_f.enableAudio = false;

    CHECK(!(LiteRtLmEngineKey::fromConfig(cfg_e) == LiteRtLmEngineKey::fromConfig(cfg_f)));
  }
}
