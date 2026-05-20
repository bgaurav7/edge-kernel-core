#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmMultimodalMapping.h"

#include <cortexkernel/core/ChatRole.h>
#include <cortexkernel/core/ContentPart.h>
#include <cortexkernel/core/ContentPartType.h>

namespace {

namespace ck   = cortexkernel::litertlm;
namespace core = cortexkernel::core;

core::ChatMessage makeMsg(core::ChatRole role,
                          std::vector<core::ContentPart> parts) {
  core::ChatMessage m;
  m.role  = role;
  m.parts = std::move(parts);
  return m;
}

core::ContentPart textPart(const std::string& text) {
  core::ContentPart p;
  p.type = core::ContentPartType::TEXT;
  p.text = text;
  return p;
}

core::ContentPart imagePart() {
  core::ContentPart p;
  p.type      = core::ContentPartType::IMAGE;
  p.image_url = "http://example.com/img.jpg";
  return p;
}

core::ContentPart audioPart() {
  core::ContentPart p;
  p.type        = core::ContentPartType::AUDIO;
  // Minimal PCM bytes. validateWavFormat only validates audio_url (file) parts;
  // audio_bytes parts are passed through without WAV format checks.
  p.audio_bytes = std::vector<int8_t>{'R','I','F','F','W','A','V','E'};
  return p;
}

}  // namespace

TEST_SUITE("stripUnavailableModalities") {

  TEST_CASE("both available — history unchanged, meta empty") {
    std::vector<core::ChatMessage> h = {
        makeMsg(core::ChatRole::USER, {textPart("hello")})};
    auto r = ck::stripUnavailableModalities(h, /*vision_ok=*/true, /*audio_ok=*/true);
    CHECK(!r.error.has_value());
    CHECK(r.meta.empty());
    REQUIRE(r.history.size() == 1);
    CHECK(r.history[0].parts.size() == 1);
    CHECK(r.history[0].parts[0].type == core::ContentPartType::TEXT);
  }

  TEST_CASE("vision unavailable — image parts stripped, text kept") {
    std::vector<core::ChatMessage> h = {
        makeMsg(core::ChatRole::USER, {textPart("describe this"), imagePart()})};
    auto r = ck::stripUnavailableModalities(h, /*vision_ok=*/false, /*audio_ok=*/true);
    CHECK(!r.error.has_value());
    REQUIRE(r.history.size() == 1);
    REQUIRE(r.history[0].parts.size() == 1);
    CHECK(r.history[0].parts[0].type == core::ContentPartType::TEXT);
    CHECK(r.meta.at("strippedVisionTurns") == "1");
    CHECK(r.meta.at("modalitiesStripped") == "vision");
    CHECK(r.meta.count("strippedAudioTurns") == 0);
  }

  TEST_CASE("audio unavailable — audio parts stripped, text kept") {
    std::vector<core::ChatMessage> h = {
        makeMsg(core::ChatRole::USER, {textPart("transcribe"), audioPart()})};
    auto r = ck::stripUnavailableModalities(h, /*vision_ok=*/true, /*audio_ok=*/false);
    CHECK(!r.error.has_value());
    REQUIRE(r.history.size() == 1);
    REQUIRE(r.history[0].parts.size() == 1);
    CHECK(r.history[0].parts[0].type == core::ContentPartType::TEXT);
    CHECK(r.meta.at("strippedAudioTurns") == "1");
    CHECK(r.meta.at("modalitiesStripped") == "audio");
    CHECK(r.meta.count("strippedVisionTurns") == 0);
  }

  TEST_CASE("image-only turn — parts become empty after strip") {
    std::vector<core::ChatMessage> h = {
        makeMsg(core::ChatRole::USER, {imagePart()})};
    auto r = ck::stripUnavailableModalities(h, /*vision_ok=*/false, /*audio_ok=*/true);
    CHECK(!r.error.has_value());
    REQUIRE(r.history.size() == 1);
    CHECK(r.history[0].parts.empty());
    CHECK(r.meta.at("strippedVisionTurns") == "1");
  }

  TEST_CASE("multiple turns — only turns containing images increment the counter") {
    std::vector<core::ChatMessage> h = {
        makeMsg(core::ChatRole::USER,      {textPart("text only")}),
        makeMsg(core::ChatRole::USER,      {imagePart()}),
        makeMsg(core::ChatRole::ASSISTANT, {textPart("ok")}),
        makeMsg(core::ChatRole::USER,      {textPart("more text"), imagePart()}),
    };
    auto r = ck::stripUnavailableModalities(h, /*vision_ok=*/false, /*audio_ok=*/true);
    CHECK(!r.error.has_value());
    CHECK(r.meta.at("strippedVisionTurns") == "2");
    // Text-only and assistant turns are unchanged.
    CHECK(r.history[0].parts.size() == 1);
    CHECK(r.history[2].parts.size() == 1);
    // Mixed turn keeps the text part.
    CHECK(r.history[3].parts.size() == 1);
    CHECK(r.history[3].parts[0].type == core::ContentPartType::TEXT);
  }

  TEST_CASE("both unavailable — both types stripped, counts independent") {
    std::vector<core::ChatMessage> h = {
        makeMsg(core::ChatRole::USER, {textPart("both"), imagePart(), audioPart()})};
    auto r = ck::stripUnavailableModalities(h, /*vision_ok=*/false, /*audio_ok=*/false);
    CHECK(!r.error.has_value());
    REQUIRE(r.history.size() == 1);
    REQUIRE(r.history[0].parts.size() == 1);
    CHECK(r.history[0].parts[0].type == core::ContentPartType::TEXT);
    CHECK(r.meta.at("strippedVisionTurns") == "1");
    CHECK(r.meta.at("strippedAudioTurns") == "1");
    const auto& ms = r.meta.at("modalitiesStripped");
    CHECK(ms.find("vision") != std::string::npos);
    CHECK(ms.find("audio") != std::string::npos);
  }

  TEST_CASE("both unavailable but no modality content — meta remains empty") {
    std::vector<core::ChatMessage> h = {
        makeMsg(core::ChatRole::USER, {textPart("pure text")})};
    auto r = ck::stripUnavailableModalities(h, /*vision_ok=*/false, /*audio_ok=*/false);
    CHECK(!r.error.has_value());
    CHECK(r.meta.empty());
    REQUIRE(r.history.size() == 1);
    CHECK(r.history[0].parts.size() == 1);
  }

  TEST_CASE("audio stripped, vision ok — image parts preserved") {
    // Verify that stripping one modality does not affect parts of another type.
    std::vector<core::ChatMessage> h = {
        makeMsg(core::ChatRole::USER, {textPart("describe and transcribe"),
                                      imagePart(), audioPart()})};
    auto r = ck::stripUnavailableModalities(h, /*vision_ok=*/true, /*audio_ok=*/false);
    CHECK(!r.error.has_value());
    REQUIRE(r.history.size() == 1);
    // TEXT and IMAGE kept; AUDIO stripped.
    REQUIRE(r.history[0].parts.size() == 2);
    CHECK(r.history[0].parts[0].type == core::ContentPartType::TEXT);
    CHECK(r.history[0].parts[1].type == core::ContentPartType::IMAGE);
    CHECK(r.meta.count("strippedVisionTurns") == 0);
    CHECK(r.meta.at("strippedAudioTurns") == "1");
  }

  TEST_CASE("original history not mutated") {
    std::vector<core::ChatMessage> h = {
        makeMsg(core::ChatRole::USER, {textPart("text"), imagePart()})};
    ck::stripUnavailableModalities(h, /*vision_ok=*/false, /*audio_ok=*/true);
    // Input unchanged — stripUnavailableModalities copies before stripping.
    REQUIRE(h[0].parts.size() == 2);
    CHECK(h[0].parts[1].type == core::ContentPartType::IMAGE);
  }
}

TEST_SUITE("finalTurnHasProcessableContent") {

  TEST_CASE("User message with non-empty TEXT — returns true") {
    std::vector<core::ChatMessage> h = {
        makeMsg(core::ChatRole::USER, {textPart("hello")})};
    CHECK(ck::LiteRtLmMultimodalMapping::finalTurnHasProcessableContent(h));
  }

  TEST_CASE("User message with only IMAGE — returns true") {
    std::vector<core::ChatMessage> h = {
        makeMsg(core::ChatRole::USER, {imagePart()})};
    CHECK(ck::LiteRtLmMultimodalMapping::finalTurnHasProcessableContent(h));
  }

  TEST_CASE("User message with only AUDIO — returns true") {
    std::vector<core::ChatMessage> h = {
        makeMsg(core::ChatRole::USER, {audioPart()})};
    CHECK(ck::LiteRtLmMultimodalMapping::finalTurnHasProcessableContent(h));
  }

  TEST_CASE("User message with empty text — returns false") {
    std::vector<core::ChatMessage> h = {
        makeMsg(core::ChatRole::USER, {textPart("")})};
    CHECK(!ck::LiteRtLmMultimodalMapping::finalTurnHasProcessableContent(h));
  }

  TEST_CASE("Empty history — returns false") {
    std::vector<core::ChatMessage> h = {};
    CHECK(!ck::LiteRtLmMultimodalMapping::finalTurnHasProcessableContent(h));
  }

  TEST_CASE("History where last turn was stripped to empty — returns false") {
    // Simulated after stripping: last user message had only an image which was removed.
    std::vector<core::ChatMessage> h = {
        makeMsg(core::ChatRole::USER, {textPart("context")}),
        makeMsg(core::ChatRole::ASSISTANT, {textPart("reply")}),
        makeMsg(core::ChatRole::USER, {}) // image was here, now empty
    };
    CHECK(!ck::LiteRtLmMultimodalMapping::finalTurnHasProcessableContent(h));
  }
}

#endif  // CK_WITH_LITERTLM
