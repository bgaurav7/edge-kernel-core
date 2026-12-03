#include <doctest/doctest.h>

#ifdef EDGEKERNEL_WITH_LITERTLM

#include <edgekernel/core/ai/ChatMessage.h>
#include <edgekernel/core/ai/ContentPart.h>
#include <edgekernel/core/ai/ContentPartBuilder.h>
#include <edgekernel/core/ai/JsonKeys.h>
#include <edgekernel/core/ai/MetadataKeys.h>
#include <edgekernel/core/ai/ToolResult.h>

#include <nlohmann/json.hpp>

#include "LiteRtLmChatMapping.h"
#include "LiteRtLmMultimodalMapping.h"
#include "LiteRtLmWire.h"

namespace {

namespace litertlm = ::edgekernel::litertlm;
namespace ai = ::edgekernel::core::ai;
using JsonKeys = ai::JsonKeys;

ai::ChatMessage makeMsg(ai::ChatRole role, std::vector<ai::ContentPart> parts) {
  ai::ChatMessage m;
  m.role = role;
  m.parts = std::move(parts);
  return m;
}

ai::ContentPart textPart(const std::string& text) {
  ai::ContentPart p;
  p.type = ai::ContentPartType::TEXT;
  p.text = text;
  return p;
}

ai::ContentPart imagePart(const std::string& data,
                          const std::string& mime = "image/jpeg") {
  ai::ContentPart p;
  p.type = ai::ContentPartType::IMAGE;
  p.data = data;
  p.mime_type = mime;
  return p;
}

ai::ContentPart audioPart(const std::string& data,
                          const std::string& mime = "audio/wav") {
  ai::ContentPart p;
  p.type = ai::ContentPartType::AUDIO;
  p.data = data;
  p.mime_type = mime;
  return p;
}

}  // namespace

TEST_SUITE("LiteRtLmChatMapping multimodal — offline unit tests") {
  TEST_CASE("IMAGE part → array content with image blob") {
    auto msg = makeMsg(ai::ChatRole::USER,
                       {textPart("Look:"), imagePart("base64data")});
    auto lm_msg = litertlm::ToLiteRtLmMessage(msg);
    auto json = lm_msg;

    CHECK(json[JsonKeys::ROLE] == litertlm::kWireRoleUser);
    REQUIRE(json[JsonKeys::CONTENT].is_array());
    REQUIRE(json[JsonKeys::CONTENT].size() == 2);
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::TYPE] == JsonKeys::TEXT);
    CHECK(json[JsonKeys::CONTENT][1][JsonKeys::TYPE] ==
          JsonKeys::TYPE_VALUE_IMAGE);
    CHECK(json[JsonKeys::CONTENT][1][JsonKeys::BLOB] == "base64data");
  }

  TEST_CASE("AUDIO part → array content with audio blob") {
    auto msg = makeMsg(ai::ChatRole::USER,
                       {textPart("Listen:"), audioPart("base64audio")});
    auto lm_msg = litertlm::ToLiteRtLmMessage(msg);
    auto json = lm_msg;

    CHECK(json[JsonKeys::ROLE] == litertlm::kWireRoleUser);
    REQUIRE(json[JsonKeys::CONTENT].is_array());
    REQUIRE(json[JsonKeys::CONTENT].size() == 2);
    CHECK(json[JsonKeys::CONTENT][1][JsonKeys::TYPE] ==
          JsonKeys::TYPE_VALUE_AUDIO);
    CHECK(json[JsonKeys::CONTENT][1][JsonKeys::BLOB] == "base64audio");
  }

  TEST_CASE("multiple images in one message — all present in array") {
    auto msg = makeMsg(ai::ChatRole::USER,
                       {imagePart("img1"), textPart("and"), imagePart("img2")});
    auto lm_msg = litertlm::ToLiteRtLmMessage(msg);
    auto json = lm_msg;

    REQUIRE(json[JsonKeys::CONTENT].size() == 3);
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::TYPE] ==
          JsonKeys::TYPE_VALUE_IMAGE);
    CHECK(json[JsonKeys::CONTENT][2][JsonKeys::TYPE] ==
          JsonKeys::TYPE_VALUE_IMAGE);
  }

  TEST_CASE("image + audio in one message — both in array") {
    auto msg =
        makeMsg(ai::ChatRole::USER,
                {textPart("Multi:"), imagePart("img"), audioPart("aud")});
    auto lm_msg = litertlm::ToLiteRtLmMessage(msg);
    auto json = lm_msg;

    REQUIRE(json[JsonKeys::CONTENT].size() == 3);
    CHECK(json[JsonKeys::CONTENT][1][JsonKeys::TYPE] ==
          JsonKeys::TYPE_VALUE_IMAGE);
    CHECK(json[JsonKeys::CONTENT][2][JsonKeys::TYPE] ==
          JsonKeys::TYPE_VALUE_AUDIO);
  }

  TEST_CASE("invalid multimodal part skipped — only text remains") {
    ai::ContentPart p;
    p.type = ai::ContentPartType::IMAGE;
    // data/mime missing

    auto msg = makeMsg(ai::ChatRole::USER, {textPart("hi"), p});
    auto lm_msg = litertlm::ToLiteRtLmMessage(msg);
    auto json = lm_msg;

    REQUIRE(json[JsonKeys::CONTENT].is_array());
    REQUIRE(json[JsonKeys::CONTENT].size() == 1);
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::TYPE] == JsonKeys::TEXT);
    CHECK(json[JsonKeys::CONTENT][0][JsonKeys::TEXT] == "hi");
  }
}

TEST_SUITE("LiteRtLmMultimodalMapping — offline unit tests") {
  TEST_CASE("toImagePart requires data and mime_type") {
    ai::ContentPart empty_image;
    empty_image.type = ai::ContentPartType::IMAGE;
    CHECK_FALSE(litertlm::LiteRtLmMultimodalMapping::toImagePart(empty_image)
                    .has_value());
    CHECK(litertlm::LiteRtLmMultimodalMapping::toImagePart(
              imagePart("abc", "image/png"))
              .has_value());
  }

  TEST_CASE("toAudioPart requires data and mime_type") {
    ai::ContentPart empty_audio;
    empty_audio.type = ai::ContentPartType::AUDIO;
    CHECK_FALSE(litertlm::LiteRtLmMultimodalMapping::toAudioPart(empty_audio)
                    .has_value());
    CHECK(litertlm::LiteRtLmMultimodalMapping::toAudioPart(
              audioPart("aud", "audio/wav"))
              .has_value());
  }

  TEST_CASE("validateWavFormat accepts RIFF/WAVE base64") {
    const std::vector<int8_t> riff_wave = {
        'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E',
    };
    const auto part =
        ai::ContentPartBuilder::from_audio_bytes(riff_wave, "audio/wav");
    CHECK_FALSE(litertlm::LiteRtLmMultimodalMapping::validateWavFormat(part)
                    .has_value());
  }

  TEST_CASE("validateWavFormat rejects non-WAV payload") {
    const auto part = audioPart("Zm9v", "audio/wav");
    const auto err =
        litertlm::LiteRtLmMultimodalMapping::validateWavFormat(part);
    REQUIRE(err.has_value());
    CHECK(err->find("WAV") != std::string::npos);
  }

  TEST_CASE("finalTurnHasProcessableContent ignores empty IMAGE") {
    ai::ContentPart p;
    p.type = ai::ContentPartType::IMAGE;
    const auto history =
        std::vector<ai::ChatMessage>{makeMsg(ai::ChatRole::USER, {p})};
    CHECK_FALSE(
        litertlm::LiteRtLmMultimodalMapping::finalTurnHasProcessableContent(
            history));
  }

  TEST_CASE("finalTurnHasProcessableContent accepts TOOL tool_results") {
    ai::ToolResult tr;
    tr.name = "get_weather";
    tr.result = R"({"temp":"15"})";
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::TOOL;
    msg.tool_results = {tr};
    CHECK(litertlm::LiteRtLmMultimodalMapping::finalTurnHasProcessableContent(
        {msg}));
  }

  TEST_CASE(
      "finalTurnHasProcessableContent accepts assistant tool_calls metadata") {
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::ASSISTANT;
    ai::ContentPart part;
    part.type = ai::ContentPartType::TEXT;
    part.text = "";
    msg.parts = {part};
    msg.metadata[ai::MetadataKeys::LITERT_WIRE_MESSAGE.c_str()] =
        R"({"role":"model","content":"","tool_calls":[]})";
    CHECK(litertlm::LiteRtLmMultimodalMapping::finalTurnHasProcessableContent(
        {msg}));
  }
}

#endif
